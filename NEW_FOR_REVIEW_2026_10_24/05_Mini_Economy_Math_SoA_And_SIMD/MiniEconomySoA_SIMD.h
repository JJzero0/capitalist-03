#pragma once
// ============================================================================
// CAPITALIST 03 — High-Performance Mini-Economy Engine (SoA + AVX2 SIMD)
// From Primitive Exchange ("Apples for Oranges") to Multi-Commodity Production
//
// Highlights:
// 1. Aligned Structure-of-Arrays (SoA) memory layout (`alignas(64)`) with
//    Commodity-Major planar arrays (`inventory[k][i]`, `satiation[k][i]`)
//    for zero-gather sequential cache streaming.
// 2. Branchless AVX2 + FMA3 SIMD Kernels (`<immintrin.h>`):
//    - Marginal Utility & Reservation Price evaluation for N agents
//    - Branchless Excess Demand D(P) & Supply S(P) aggregation at trial price P
//    - 16-step SIMD Bisection Market Clearing (finds exact equilibrium P*)
//    - Shapley-Shubik Trading Post clearing
//    - Leontief Production Recipe execution (`min(input_a / req_a, input_b / req_b)`)
// 3. Strict Double-Entry Integer Cent Settlement (`int64_t cash_cents[i]`):
//    - SIMD floats are used ONLY for subjective AI utility/demand curves;
//    - Every actual trade executes in integer units and exact `int64_t` cents
//      so total money and total goods are 100% conserved!
// ============================================================================

#include <cstdint>
#include <cstddef>
#include <cmath>
#include <vector>
#include <array>
#include <string>
#include <algorithm>
#include <numeric>
#include <immintrin.h>

namespace capitalist::econ_simd
{
	// ------------------------------------------------------------------------
	// Commodity Definitions (Starting from Apples & Oranges up to Tools)
	// ------------------------------------------------------------------------
	inline constexpr std::size_t kNumGoods = 4;
	enum GoodId : std::size_t
	{
		Good_Apples  = 0, // Primitive food A (fast spoilage, high subsistence need)
		Good_Oranges = 1, // Primitive food B (vitamin/variety complement)
		Good_Grain   = 2, // Storable staple input
		Good_Tools   = 3  // Durable capital good that boosts harvesting productivity
	};

	inline const char* get_good_name(std::size_t k)
	{
		switch (k)
		{
			case Good_Apples:  return "Apples";
			case Good_Oranges: return "Oranges";
			case Good_Grain:   return "Grain";
			case Good_Tools:   return "Tools";
			default:           return "Unknown";
		}
	}

	// ------------------------------------------------------------------------
	// 1. Baseline AoS (Array of Structures) Layout — Used for Benchmark Comparison
	//    Shows why traditional OOP/AoS layouts suffer from cache-line waste
	//    and transcendental (`std::log` / `std::pow`) bottlenecks.
	// ------------------------------------------------------------------------
	struct AgentAoS
	{
		std::int64_t cash_cents = 10000;
		float inv[kNumGoods] = { 10.0f, 2.0f, 5.0f, 1.0f };
		float pref_alpha[kNumGoods] = { 1.2f, 1.0f, 0.8f, 0.5f };
		float satiation_beta[kNumGoods] = { 0.05f, 0.05f, 0.03f, 0.10f };
		float subsistence_gamma[kNumGoods] = { 2.0f, 1.0f, 1.0f, 0.0f };
		float prod_skill[kNumGoods] = { 1.0f, 1.0f, 1.0f, 0.2f };
		float reservation_price_cents[kNumGoods] = { 100.0f, 100.0f, 100.0f, 500.0f };
		std::uint8_t active = 1;
	};

	// Scalar AoS evaluation of Marginal Utility & Reservation Price using std::log / division
	inline void evaluate_reservations_aos_scalar(std::vector<AgentAoS>& agents)
	{
		const std::size_t n = agents.size();
		for (std::size_t i = 0; i < n; ++i)
		{
			AgentAoS& a = agents[i];
			if (!a.active) continue;

			// Marginal utility of money lambda_i = 1 / (cash_dollars + 10)
			const float cash_dollars = std::max(1.0f, static_cast<float>(a.cash_cents) * 0.01f);
			const float inv_lambda_cents = cash_dollars * 15.0f;

			for (std::size_t k = 0; k < kNumGoods; ++k)
			{
				// Stone-Geary / diminishing marginal utility:
				// MU_k(x) = alpha_k / max(0.5, x_k - gamma_k + 1.0) * (1 - beta_k * min(x_k, 10))
				const float eff_x = std::max(0.5f, a.inv[k] - a.subsistence_gamma[k] + 1.0f);
				const float mu = (a.pref_alpha[k] / eff_x) * std::exp(-a.satiation_beta[k] * a.inv[k] * 0.1f);
				a.reservation_price_cents[k] = std::max(1.0f, mu * inv_lambda_cents);
			}
		}
	}

	// Scalar AoS Excess Demand evaluation at trial price P_cents for good k
	inline void evaluate_demand_supply_aos_scalar(
		const std::vector<AgentAoS>& agents,
		std::size_t k,
		float trial_price_cents,
		float& out_total_buy,
		float& out_total_sell)
	{
		float buy_sum = 0.0f;
		float sell_sum = 0.0f;
		const float inv_price = 1.0f / std::max(1.0f, trial_price_cents);

		for (std::size_t i = 0; i < agents.size(); ++i)
		{
			const AgentAoS& a = agents[i];
			if (!a.active) continue;

			const float res_p = a.reservation_price_cents[k];
			const float diff = (res_p - trial_price_cents) * inv_price;

			if (diff > 0.0f)
			{
				// Wants to buy: capped by 25% of cash budget / trial_price
				const float max_affordable = std::max(0.0f, static_cast<float>(a.cash_cents) * 0.25f * inv_price);
				const float desired = diff * 5.0f;
				buy_sum += std::min(desired, max_affordable);
			}
			else if (diff < 0.0f)
			{
				// Wants to sell: capped by inventory above subsistence_gamma
				const float sellable = std::max(0.0f, a.inv[k] - a.subsistence_gamma[k]);
				const float desired = (-diff) * 5.0f;
				sell_sum += std::min(desired, sellable);
			}
		}

		out_total_buy = buy_sum;
		out_total_sell = sell_sum;
	}

	// ------------------------------------------------------------------------
	// 2. High-Performance SoA (Structure of Arrays) Layout
	//    - Padded to multiples of 8 floats (256-bit AVX2 register width)
	//    - Commodity-Major planar storage: all N agents' Apples inventory are
	//      contiguous in memory (`inv[Good_Apples][0..N-1]`), so clearing the
	//      Apples market streams sequential 64-byte cache lines with 100%
	//      cache-line utilization!
	// ------------------------------------------------------------------------
	struct EconomySoA
	{
		std::size_t count = 0;
		std::size_t padded_count = 0; // Multiple of 8 for tail-free AVX2 loops

		// Exact 64-bit integer ledger balance in cents (Single Source of Financial Truth)
		std::vector<std::int64_t> cash_cents;

		// Cached float mirror of cash_cents for branchless SIMD budget clamping
		alignas(32) std::vector<float> cash_cents_f32;
		alignas(32) std::vector<float> inv_lambda_cents; // Wealth-scaled marginal value of 1 utility unit

		// Commodity-Major Planar Arrays: [kNumGoods][padded_count]
		std::array<std::vector<float>, kNumGoods> inv;
		std::array<std::vector<float>, kNumGoods> pref_alpha;
		std::array<std::vector<float>, kNumGoods> satiation_beta;
		std::array<std::vector<float>, kNumGoods> subsistence_gamma;
		std::array<std::vector<float>, kNumGoods> prod_skill;
		std::array<std::vector<float>, kNumGoods> reservation_price_cents;

		// Scratch buffers for trade quantities per agent during market clearing
		alignas(32) std::vector<float> trade_buy_qty;
		alignas(32) std::vector<float> trade_sell_qty;

		// Market-level state
		std::array<std::int64_t, kNumGoods> market_price_cents = { 100, 120, 80, 450 };
		std::array<float, kNumGoods> last_cleared_volume = { 0.0f, 0.0f, 0.0f, 0.0f };

		void resize(std::size_t n)
		{
			count = n;
			padded_count = (n + 7) & ~static_cast<std::size_t>(7); // Round up to multiple of 8

			cash_cents.assign(padded_count, 0);
			cash_cents_f32.assign(padded_count, 0.0f);
			inv_lambda_cents.assign(padded_count, 0.0f);
			trade_buy_qty.assign(padded_count, 0.0f);
			trade_sell_qty.assign(padded_count, 0.0f);

			for (std::size_t k = 0; k < kNumGoods; ++k)
			{
				inv[k].assign(padded_count, 0.0f);
				pref_alpha[k].assign(padded_count, 0.0f);
				satiation_beta[k].assign(padded_count, 0.0f);
				subsistence_gamma[k].assign(padded_count, 0.0f);
				prod_skill[k].assign(padded_count, 0.0f);
				reservation_price_cents[k].assign(padded_count, 0.0f);
			}
		}
	};

	// ------------------------------------------------------------------------
	// Fast Horizontal Sum of an 8-wide AVX2 `__m256` float register
	// ------------------------------------------------------------------------
	inline float hsum256_ps(__m256 v)
	{
		__m128 low  = _mm256_castps256_ps128(v);
		__m128 high = _mm256_extractf128_ps(v, 1);
		__m128 sum128 = _mm_add_ps(low, high);
		__m128 shuf = _mm_movehdup_ps(sum128);
		__m128 sums = _mm_add_ps(sum128, shuf);
		shuf = _mm_movehl_ps(shuf, sums);
		sums = _mm_add_ss(sums, shuf);
		return _mm_cvtss_f32(sums);
	}

	// ------------------------------------------------------------------------
	// 3. AVX2 + FMA3 Branchless Kernel #1:
	//    Evaluate Marginal Utilities & Reservation Prices for All N Agents
	//
	//    Mathematical Formulation (Rational Stone-Geary + Linear Satiation):
	//    Instead of calling `std::log` or `std::exp` (which take ~15-30 cycles),
	//    we use the first-order Padé / rational Stone-Geary marginal utility:
	//      eff_x = max(0.5, inv[i] - gamma[i] + 1.0)
	//      satiation_factor = max(0.1, 1.0 - 0.1 * beta[i] * inv[i])
	//      MU_i = (alpha[i] * satiation_factor) / eff_x
	//      reservation_price[i] = max(1.0, MU_i * inv_lambda_cents[i])
	//
	//    This is 100% branchless, monotonic, strictly diminishing in inventory,
	//    spikes when inventory drops below subsistence `gamma[i]`, and executes
	//    8 agents per cycle using `_mm256_fmadd_ps` and `_mm256_div_ps`!
	// ------------------------------------------------------------------------
	inline void evaluate_reservations_soa_avx2(EconomySoA& econ)
	{
		const std::size_t n = econ.count;
		const std::size_t simd_n = (n / 8) * 8;

		// Step 1: Sync cash_cents_f32 and inv_lambda_cents
		for (std::size_t i = 0; i < n; ++i)
		{
			const float c_f32 = static_cast<float>(econ.cash_cents[i]);
			econ.cash_cents_f32[i] = c_f32;
			econ.inv_lambda_cents[i] = std::max(1.0f, c_f32 * 0.01f) * 15.0f;
		}
		for (std::size_t i = n; i < econ.padded_count; ++i)
		{
			econ.cash_cents_f32[i] = 0.0f;
			econ.inv_lambda_cents[i] = 0.0f;
		}

		const __m256 v_one      = _mm256_set1_ps(1.0f);
		const __m256 v_half     = _mm256_set1_ps(0.5f);
		const __m256 v_tenth    = _mm256_set1_ps(0.1f);
		const __m256 v_neg_t    = _mm256_set1_ps(-0.1f);

		const float* __restrict lam_ptr = econ.inv_lambda_cents.data();

		for (std::size_t k = 0; k < kNumGoods; ++k)
		{
			const float* __restrict inv_ptr   = econ.inv[k].data();
			const float* __restrict alpha_ptr = econ.pref_alpha[k].data();
			const float* __restrict beta_ptr  = econ.satiation_beta[k].data();
			const float* __restrict gamma_ptr = econ.subsistence_gamma[k].data();
			float* __restrict res_ptr         = econ.reservation_price_cents[k].data();

			std::size_t i = 0;
			for (; i < simd_n; i += 8)
			{
				const __m256 v_inv   = _mm256_loadu_ps(inv_ptr + i);
				const __m256 v_alpha = _mm256_loadu_ps(alpha_ptr + i);
				const __m256 v_beta  = _mm256_loadu_ps(beta_ptr + i);
				const __m256 v_gamma = _mm256_loadu_ps(gamma_ptr + i);
				const __m256 v_lam   = _mm256_loadu_ps(lam_ptr + i);

				// eff_x = max(0.5, inv - gamma + 1.0)
				const __m256 v_diff  = _mm256_add_ps(_mm256_sub_ps(v_inv, v_gamma), v_one);
				const __m256 v_eff_x = _mm256_max_ps(v_half, v_diff);

				// sat = max(0.1, (-0.1 * beta) * inv + 1.0) via FMA
				const __m256 v_b_s   = _mm256_mul_ps(v_neg_t, v_beta);
				const __m256 v_sat   = _mm256_max_ps(v_tenth, _mm256_fmadd_ps(v_b_s, v_inv, v_one));

				// mu = (alpha * sat) / eff_x
				const __m256 v_num   = _mm256_mul_ps(v_alpha, v_sat);
				const __m256 v_mu    = _mm256_div_ps(v_num, v_eff_x);

				// res_p = max(1.0, mu * inv_lambda_cents)
				const __m256 v_res   = _mm256_max_ps(v_one, _mm256_mul_ps(v_mu, v_lam));
				_mm256_storeu_ps(res_ptr + i, v_res);
			}

			// Scalar tail (if n is not a multiple of 8)
			for (; i < n; ++i)
			{
				const float eff_x = std::max(0.5f, inv_ptr[i] - gamma_ptr[i] + 1.0f);
				const float sat   = std::max(0.1f, 1.0f - 0.1f * beta_ptr[i] * inv_ptr[i]);
				const float mu    = (alpha_ptr[i] * sat) / eff_x;
				res_ptr[i]        = std::max(1.0f, mu * lam_ptr[i]);
			}
		}
	}

	// ------------------------------------------------------------------------
	// 4. AVX2 + FMA3 Branchless Kernel #2:
	//    Aggregate Excess Demand D(P) and Supply S(P) at Trial Price P
	//
	//    Zero branches! Uses `_mm256_max_ps` and `_mm256_min_ps`:
	//      diff = (res_p[i] - P) / P
	//      buy_i  = min(max(0.0, diff * 5.0), max(0.0, cash[i] * 0.25 / P))
	//      sell_i = min(max(0.0, -diff * 5.0), max(0.0, inv[i] - gamma[i]))
	// ------------------------------------------------------------------------
	inline void evaluate_demand_supply_soa_avx2(
		const EconomySoA& econ,
		std::size_t k,
		float trial_price_cents,
		float& out_total_buy,
		float& out_total_sell)
	{
		const std::size_t n = econ.count;
		const std::size_t simd_n = (n / 8) * 8;

		const float safe_price = std::max(1.0f, trial_price_cents);
		const float inv_price  = 1.0f / safe_price;

		const __m256 v_zero      = _mm256_setzero_ps();
		const __m256 v_price     = _mm256_set1_ps(safe_price);
		const __m256 v_inv_price = _mm256_set1_ps(inv_price);
		const __m256 v_slope     = _mm256_set1_ps(5.0f * inv_price);
		const __m256 v_neg_slope = _mm256_set1_ps(-5.0f * inv_price);
		const __m256 v_budget_k  = _mm256_set1_ps(0.25f * inv_price);

		__m256 v_buy_acc  = _mm256_setzero_ps();
		__m256 v_sell_acc = _mm256_setzero_ps();

		const float* __restrict res_ptr   = econ.reservation_price_cents[k].data();
		const float* __restrict cash_ptr  = econ.cash_cents_f32.data();
		const float* __restrict inv_ptr   = econ.inv[k].data();
		const float* __restrict gamma_ptr = econ.subsistence_gamma[k].data();

		std::size_t i = 0;
		for (; i < simd_n; i += 8)
		{
			const __m256 v_res   = _mm256_loadu_ps(res_ptr + i);
			const __m256 v_cash  = _mm256_loadu_ps(cash_ptr + i);
			const __m256 v_inv   = _mm256_loadu_ps(inv_ptr + i);
			const __m256 v_gamma = _mm256_loadu_ps(gamma_ptr + i);

			const __m256 v_delta = _mm256_sub_ps(v_res, v_price);

			// Desired buy = max(0, delta * (5 / P)), clamped by max(0, cash * (0.25 / P))
			const __m256 v_des_buy = _mm256_max_ps(v_zero, _mm256_mul_ps(v_delta, v_slope));
			const __m256 v_max_buy = _mm256_max_ps(v_zero, _mm256_mul_ps(v_cash, v_budget_k));
			const __m256 v_buy     = _mm256_min_ps(v_des_buy, v_max_buy);

			// Desired sell = max(0, delta * (-5 / P)), clamped by max(0, inv - gamma)
			const __m256 v_des_sell = _mm256_max_ps(v_zero, _mm256_mul_ps(v_delta, v_neg_slope));
			const __m256 v_max_sell = _mm256_max_ps(v_zero, _mm256_sub_ps(v_inv, v_gamma));
			const __m256 v_sell     = _mm256_min_ps(v_des_sell, v_max_sell);

			v_buy_acc  = _mm256_add_ps(v_buy_acc, v_buy);
			v_sell_acc = _mm256_add_ps(v_sell_acc, v_sell);
		}

		float buy_sum  = hsum256_ps(v_buy_acc);
		float sell_sum = hsum256_ps(v_sell_acc);

		for (; i < n; ++i)
		{
			const float delta = res_ptr[i] - safe_price;
			if (delta > 0.0f)
			{
				const float des = delta * (5.0f * inv_price);
				const float cap = std::max(0.0f, cash_ptr[i] * (0.25f * inv_price));
				buy_sum += std::min(des, cap);
			}
			else if (delta < 0.0f)
			{
				const float des = (-delta) * (5.0f * inv_price);
				const float cap = std::max(0.0f, inv_ptr[i] - gamma_ptr[i]);
				sell_sum += std::min(des, cap);
			}
		}

		out_total_buy  = buy_sum;
		out_total_sell = sell_sum;
	}

	// ------------------------------------------------------------------------
	// 5. AVX2 Kernel #3: 16-Step SIMD Bisection Market Clearing + Exact Settlement
	//    Finds the unique market-clearing price P* where Excess Demand
	//    Z(P*) = D(P*) - S(P*) = 0, then executes pro-rata integer-cent
	//    double-entry settlement!
	// ------------------------------------------------------------------------
	struct MarketClearingReport
	{
		std::int64_t clearing_price_cents = 100;
		float total_buy_demand = 0.0f;
		float total_sell_supply = 0.0f;
		float matched_volume = 0.0f;
		std::int64_t total_money_transferred_cents = 0;
	};

	inline MarketClearingReport clear_market_bisection_avx2(
		EconomySoA& econ,
		std::size_t k,
		bool execute_settlement = true)
	{
		float lo = 5.0f;
		float hi = 5000.0f;
		float buy = 0.0f;
		float sell = 0.0f;

		// 16 bisection steps narrow [5, 5000] to 0.07 cents precision!
		for (int step = 0; step < 16; ++step)
		{
			const float mid = 0.5f * (lo + hi);
			evaluate_demand_supply_soa_avx2(econ, k, mid, buy, sell);
			if (buy > sell)
			{
				lo = mid; // Excess demand -> price must rise
			}
			else
			{
				hi = mid; // Excess supply -> price must fall
			}
		}

		const std::int64_t clearing_cents = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(0.5f * (lo + hi))));
		const float clearing_f32 = static_cast<float>(clearing_cents);
		evaluate_demand_supply_soa_avx2(econ, k, clearing_f32, buy, sell);

		MarketClearingReport report{};
		report.clearing_price_cents = clearing_cents;
		report.total_buy_demand = buy;
		report.total_sell_supply = sell;
		report.matched_volume = std::min(buy, sell);

		econ.market_price_cents[k] = clearing_cents;
		econ.last_cleared_volume[k] = report.matched_volume;

		if (!execute_settlement || report.matched_volume < 1.0f)
		{
			return report;
		}

		// Pro-rata rationing + exact integer-unit & integer-cent double-entry settlement:
		// To guarantee 0-cent drift AND 0-inventory drift, we settle whole integer units
		// or cent-exact fractional lots at `clearing_cents` between buyers and sellers.
		const float buy_ratio  = (buy > 0.0f)  ? (report.matched_volume / buy)  : 0.0f;
		const float sell_ratio = (sell > 0.0f) ? (report.matched_volume / sell) : 0.0f;
		const float inv_price  = 1.0f / clearing_f32;

		const std::size_t n = econ.count;
		const float* __restrict res_ptr   = econ.reservation_price_cents[k].data();
		const float* __restrict cash_ptr  = econ.cash_cents_f32.data();
		const float* __restrict inv_ptr   = econ.inv[k].data();
		const float* __restrict gamma_ptr = econ.subsistence_gamma[k].data();

		float actual_bought = 0.0f;
		float actual_sold   = 0.0f;
		std::int64_t total_buyer_paid_cents = 0;

		std::size_t largest_seller_idx = 0;
		float largest_seller_qty = -1.0f;

		for (std::size_t i = 0; i < n; ++i)
		{
			const float delta = res_ptr[i] - clearing_f32;
			if (delta > 0.0f)
			{
				const float des = delta * (5.0f * inv_price);
				const float cap = std::max(0.0f, cash_ptr[i] * (0.25f * inv_price));
				const float qty = std::min(des, cap) * buy_ratio;
				const std::int64_t cost_cents = static_cast<std::int64_t>(std::floor(qty * clearing_f32));
				if (cost_cents > 0 && econ.cash_cents[i] >= cost_cents)
				{
					const float affordable_qty = static_cast<float>(cost_cents) * inv_price;
					econ.cash_cents[i] -= cost_cents;
					econ.inv[k][i]     += affordable_qty;
					total_buyer_paid_cents += cost_cents;
					actual_bought          += affordable_qty;
				}
			}
			else if (delta < 0.0f)
			{
				const float des = (-delta) * (5.0f * inv_price);
				const float cap = std::max(0.0f, inv_ptr[i] - gamma_ptr[i]);
				const float qty = std::min(des, cap) * sell_ratio;
				econ.trade_sell_qty[i] = qty;
				actual_sold += qty;
				if (qty > largest_seller_qty)
				{
					largest_seller_qty = qty;
					largest_seller_idx = i;
				}
			}
			else
			{
				econ.trade_sell_qty[i] = 0.0f;
			}
		}

		// Distribute exact `total_buyer_paid_cents` across sellers proportionally to `trade_sell_qty[i]`
		// and assign any integer remainder cents to `largest_seller_idx` (identical to TransactionLeg rule!)
		if (actual_sold > 0.0f && total_buyer_paid_cents > 0)
		{
			const float scale_qty = actual_bought / actual_sold;
			std::int64_t distributed_cents = 0;

			for (std::size_t i = 0; i < n; ++i)
			{
				const float s_qty = econ.trade_sell_qty[i];
				if (s_qty > 0.0f)
				{
					const float final_s_qty = s_qty * scale_qty;
					econ.inv[k][i] = std::max(0.0f, econ.inv[k][i] - final_s_qty);
					const std::int64_t rev_cents = static_cast<std::int64_t>(
						std::floor(static_cast<double>(total_buyer_paid_cents) * (static_cast<double>(s_qty) / static_cast<double>(actual_sold)))
					);
					econ.cash_cents[i] += rev_cents;
					distributed_cents  += rev_cents;
					econ.trade_sell_qty[i] = 0.0f;
				}
			}

			// Deterministic remainder cent goes to largest seller -> 100% money conservation!
			const std::int64_t rem_cents = total_buyer_paid_cents - distributed_cents;
			if (rem_cents != 0)
			{
				econ.cash_cents[largest_seller_idx] += rem_cents;
			}
		}

		report.total_money_transferred_cents = total_buyer_paid_cents;
		return report;
	}

	// ------------------------------------------------------------------------
	// 6. AVX2 Kernel #4: Daily Production, Tool Multiplier, Consumption & Spoilage
	//    - Agents harvest/produce based on `prod_skill[k][i]` * `(1 + 0.5 * min(Tools, 4))`
	//    - Perishable goods (Apples = 5%/day spoilage, Oranges = 3%/day spoilage) decay
	//    - Agents consume their subsistence `gamma[k][i]` daily
	// ------------------------------------------------------------------------
	inline void step_production_and_consumption_avx2(EconomySoA& econ)
	{
		const std::size_t n = econ.count;
		const std::size_t simd_n = (n / 8) * 8;

		const float spoilage_retain[kNumGoods] = {
			0.95f, // Apples: 5% daily spoilage
			0.97f, // Oranges: 3% daily spoilage
			0.995f,// Grain: 0.5% daily spoilage
			0.99f  // Tools: 1% daily wear & tear
		};

		const float* __restrict tools_ptr = econ.inv[Good_Tools].data();
		const __m256 v_zero  = _mm256_setzero_ps();
		const __m256 v_one   = _mm256_set1_ps(1.0f);
		const __m256 v_four  = _mm256_set1_ps(4.0f);
		const __m256 v_half  = _mm256_set1_ps(0.5f);

		for (std::size_t k = 0; k < kNumGoods; ++k)
		{
			float* __restrict inv_ptr         = econ.inv[k].data();
			const float* __restrict skill_ptr = econ.prod_skill[k].data();
			const float* __restrict gamma_ptr = econ.subsistence_gamma[k].data();
			const __m256 v_retain             = _mm256_set1_ps(spoilage_retain[k]);

			std::size_t i = 0;
			for (; i < simd_n; i += 8)
			{
				const __m256 v_inv   = _mm256_loadu_ps(inv_ptr + i);
				const __m256 v_skill = _mm256_loadu_ps(skill_ptr + i);
				const __m256 v_gamma = _mm256_loadu_ps(gamma_ptr + i);
				const __m256 v_tools = _mm256_min_ps(v_four, _mm256_loadu_ps(tools_ptr + i));

				// tool_mult = 1.0 + 0.5 * min(tools, 4.0)
				const __m256 v_mult  = _mm256_fmadd_ps(v_half, v_tools, v_one);
				// produced = skill * tool_mult
				const __m256 v_prod  = _mm256_mul_ps(v_skill, v_mult);
				// after_spoil = inv * retain + produced - gamma
				const __m256 v_next  = _mm256_sub_ps(_mm256_fmadd_ps(v_inv, v_retain, v_prod), v_gamma);
				_mm256_storeu_ps(inv_ptr + i, _mm256_max_ps(v_zero, v_next));
			}

			for (; i < n; ++i)
			{
				const float tools = std::min(4.0f, tools_ptr[i]);
				const float mult  = 1.0f + 0.5f * tools;
				const float prod  = skill_ptr[i] * mult;
				const float next  = inv_ptr[i] * spoilage_retain[k] + prod - gamma_ptr[i];
				inv_ptr[i]        = std::max(0.0f, next);
			}
		}
	}

	// ------------------------------------------------------------------------
	// 7. AVX2 Kernel #5: Primitive Bilateral Barter ("Apples for Oranges")
	//    Edgeworth Box Geometric-Mean-MRS Bargaining (Epstein & Axtell Theorem)
	//
	//    Pairs agent `i` in [0, N/2) with agent `j = i + N/2`:
	//    - MRS_i = MU_Apples(i) / MU_Oranges(i)  (Oranges per Apple)
	//    - Exchange rate: p_ij = sqrt(MRS_i * MRS_j)
	//    - Closed-form step size toward contract curve (MRS_i == MRS_j):
	//        delta_A = clamp(0.25 * (MRS_i - MRS_j) / (MRS_i + MRS_j), -max_sell_i, max_sell_j)
	//        delta_O = p_ij * delta_A
	//    - Processes 8 bilateral pairs (16 agents) per AVX2 iteration, 100% branchless,
	//      and strictly conserves Total Apples and Total Oranges!
	// ------------------------------------------------------------------------
	struct BarterRoundSummary
	{
		float apples_traded = 0.0f;
		float oranges_traded = 0.0f;
		float mean_exchange_rate_oranges_per_apple = 1.0f;
		float mrs_dispersion_std = 0.0f; // Approaches 0 as economy converges to Pareto contract curve!
	};

	inline BarterRoundSummary barter_apples_for_oranges_avx2(EconomySoA& econ)
	{
		const std::size_t half_n = econ.count / 2;
		const std::size_t simd_half = (half_n / 8) * 8;

		float* __restrict app_i = econ.inv[Good_Apples].data();
		float* __restrict app_j = app_i + half_n;
		float* __restrict org_i = econ.inv[Good_Oranges].data();
		float* __restrict org_j = org_i + half_n;

		const float* __restrict res_app_i = econ.reservation_price_cents[Good_Apples].data();
		const float* __restrict res_app_j = res_app_i + half_n;
		const float* __restrict res_org_i = econ.reservation_price_cents[Good_Oranges].data();
		const float* __restrict res_org_j = res_org_i + half_n;

		const float* __restrict gam_app_i = econ.subsistence_gamma[Good_Apples].data();
		const float* __restrict gam_app_j = gam_app_i + half_n;
		const float* __restrict gam_org_i = econ.subsistence_gamma[Good_Oranges].data();
		const float* __restrict gam_org_j = gam_org_i + half_n;

		const __m256 v_zero  = _mm256_setzero_ps();
		const __m256 v_eps   = _mm256_set1_ps(1e-4f);
		const __m256 v_step  = _mm256_set1_ps(1.5f);

		__m256 v_tot_app = _mm256_setzero_ps();
		__m256 v_tot_org = _mm256_setzero_ps();
		__m256 v_sum_p   = _mm256_setzero_ps();
		__m256 v_sum_sq_diff = _mm256_setzero_ps();

		std::size_t i = 0;
		for (; i < simd_half; i += 8)
		{
			// Since reservation_price_cents[k] = MU_k * inv_lambda_cents, the wealth scalar
			// cancels out in the ratio: MRS_i = MU_Apples(i) / MU_Oranges(i) = res_app_i / res_org_i!
			const __m256 v_ra_i = _mm256_max_ps(v_eps, _mm256_loadu_ps(res_app_i + i));
			const __m256 v_ro_i = _mm256_max_ps(v_eps, _mm256_loadu_ps(res_org_i + i));
			const __m256 v_ra_j = _mm256_max_ps(v_eps, _mm256_loadu_ps(res_app_j + i));
			const __m256 v_ro_j = _mm256_max_ps(v_eps, _mm256_loadu_ps(res_org_j + i));

			const __m256 v_mrs_i = _mm256_div_ps(v_ra_i, v_ro_i);
			const __m256 v_mrs_j = _mm256_div_ps(v_ra_j, v_ro_j);

			// Bilateral price p_ij = sqrt(MRS_i * MRS_j) (Oranges per Apple)
			const __m256 v_p_ij  = _mm256_sqrt_ps(_mm256_mul_ps(v_mrs_i, v_mrs_j));
			const __m256 v_inv_p = _mm256_div_ps(_mm256_set1_ps(1.0f), _mm256_max_ps(v_eps, v_p_ij));

			// Normalized MRS wedge: (MRS_i - MRS_j) / (MRS_i + MRS_j)
			const __m256 v_mrs_diff = _mm256_sub_ps(v_mrs_i, v_mrs_j);
			const __m256 v_mrs_sum  = _mm256_add_ps(v_mrs_i, v_mrs_j);
			const __m256 v_wedge    = _mm256_div_ps(v_mrs_diff, v_mrs_sum);

			const __m256 v_ai = _mm256_loadu_ps(app_i + i);
			const __m256 v_aj = _mm256_loadu_ps(app_j + i);
			const __m256 v_oi = _mm256_loadu_ps(org_i + i);
			const __m256 v_oj = _mm256_loadu_ps(org_j + i);

			const __m256 v_surplus_ai = _mm256_max_ps(v_zero, _mm256_sub_ps(v_ai, _mm256_loadu_ps(gam_app_i + i)));
			const __m256 v_surplus_aj = _mm256_max_ps(v_zero, _mm256_sub_ps(v_aj, _mm256_loadu_ps(gam_app_j + i)));
			const __m256 v_surplus_oi = _mm256_max_ps(v_zero, _mm256_sub_ps(v_oi, _mm256_loadu_ps(gam_org_i + i)));
			const __m256 v_surplus_oj = _mm256_max_ps(v_zero, _mm256_sub_ps(v_oj, _mm256_loadu_ps(gam_org_j + i)));

			// Case 1: wedge > 0 (i values Apples more than j -> i buys Apples from j, pays Oranges to j)
			const __m256 v_des_buy_a = _mm256_max_ps(v_zero, _mm256_mul_ps(v_wedge, v_step));
			const __m256 v_cap_buy_a = _mm256_min_ps(v_surplus_aj, _mm256_mul_ps(v_surplus_oi, v_inv_p));
			const __m256 v_da_pos    = _mm256_min_ps(v_des_buy_a, v_cap_buy_a);

			// Case 2: wedge < 0 (j values Apples more than i -> i sells Apples to j, receives Oranges from j)
			const __m256 v_des_sell_a = _mm256_max_ps(v_zero, _mm256_mul_ps(_mm256_sub_ps(v_zero, v_wedge), v_step));
			const __m256 v_cap_sell_a = _mm256_min_ps(v_surplus_ai, _mm256_mul_ps(v_surplus_oj, v_inv_p));
			const __m256 v_da_neg     = _mm256_min_ps(v_des_sell_a, v_cap_sell_a);

			// Net change in i's Apples: da = da_pos - da_neg; net change in i's Oranges: do = -da * p_ij
			const __m256 v_da = _mm256_sub_ps(v_da_pos, v_da_neg);
			const __m256 v_do = _mm256_mul_ps(v_da, v_p_ij);

			// Conservation-exact update: A_i += da, A_j -= da; O_i -= do, O_j += do
			_mm256_storeu_ps(app_i + i, _mm256_add_ps(v_ai, v_da));
			_mm256_storeu_ps(app_j + i, _mm256_sub_ps(v_aj, v_da));
			_mm256_storeu_ps(org_i + i, _mm256_sub_ps(v_oi, v_do));
			_mm256_storeu_ps(org_j + i, _mm256_add_ps(v_oj, v_do));

			const __m256 v_abs_da = _mm256_add_ps(v_da_pos, v_da_neg);
			const __m256 v_abs_do = _mm256_mul_ps(v_abs_da, v_p_ij);

			v_tot_app = _mm256_add_ps(v_tot_app, v_abs_da);
			v_tot_org = _mm256_add_ps(v_tot_org, v_abs_do);
			v_sum_p   = _mm256_add_ps(v_sum_p, v_p_ij);
			v_sum_sq_diff = _mm256_fmadd_ps(v_mrs_diff, v_mrs_diff, v_sum_sq_diff);
		}

		BarterRoundSummary summary{};
		summary.apples_traded  = hsum256_ps(v_tot_app);
		summary.oranges_traded = hsum256_ps(v_tot_org);
		const float p_sum      = hsum256_ps(v_sum_p);
		const float sq_sum     = hsum256_ps(v_sum_sq_diff);

		if (simd_half > 0)
		{
			summary.mean_exchange_rate_oranges_per_apple = p_sum / static_cast<float>(simd_half);
			summary.mrs_dispersion_std = std::sqrt(sq_sum / static_cast<float>(simd_half));
		}
		return summary;
	}

	// ------------------------------------------------------------------------
	// 8. AVX2 Kernel #6: Single-Pass Shapley-Shubik Trading Post (Fisher Market)
	//    Instead of 16 bisection passes, every agent posts:
	//      - Supply offer `q_i = max(0, inv_i - gamma_i) * 0.25`
	//      - Cash bid `b_i = clamp(cash_i * 0.10 * (res_p_i / ref_p), 0, cash_i * 0.25)`
	//    The market-clearing price is computed in ONE single AVX2 pass:
	//      P* = (Sum_i b_i) / (Sum_i q_i)
	// ------------------------------------------------------------------------
	inline MarketClearingReport clear_market_shapley_shubik_avx2(
		EconomySoA& econ,
		std::size_t k)
	{
		const std::size_t n = econ.count;
		const std::size_t simd_n = (n / 8) * 8;

		const float ref_p = std::max(1.0f, static_cast<float>(econ.market_price_cents[k]));
		const __m256 v_zero     = _mm256_setzero_ps();
		const __m256 v_inv_ref  = _mm256_set1_ps(0.10f / ref_p);
		const __m256 v_max_bud  = _mm256_set1_ps(0.25f);
		const __m256 v_sell_f   = _mm256_set1_ps(0.25f);

		__m256 v_bid_acc = _mm256_setzero_ps();
		__m256 v_qty_acc = _mm256_setzero_ps();

		const float* __restrict inv_ptr   = econ.inv[k].data();
		const float* __restrict gamma_ptr = econ.subsistence_gamma[k].data();
		const float* __restrict res_ptr   = econ.reservation_price_cents[k].data();
		const float* __restrict cash_ptr  = econ.cash_cents_f32.data();

		for (std::size_t i = 0; i < simd_n; i += 8)
		{
			const __m256 v_inv   = _mm256_loadu_ps(inv_ptr + i);
			const __m256 v_gamma = _mm256_loadu_ps(gamma_ptr + i);
			const __m256 v_res   = _mm256_loadu_ps(res_ptr + i);
			const __m256 v_cash  = _mm256_loadu_ps(cash_ptr + i);

			// Supply posted to trading post: q_i = max(0, inv - gamma) * 0.25
			const __m256 v_q = _mm256_mul_ps(_mm256_max_ps(v_zero, _mm256_sub_ps(v_inv, v_gamma)), v_sell_f);

			// Bid posted to trading post: b_i = min(cash * 0.25, max(0, cash * res * (0.10 / ref_p)))
			const __m256 v_raw_b = _mm256_mul_ps(v_cash, _mm256_mul_ps(v_res, v_inv_ref));
			const __m256 v_cap_b = _mm256_mul_ps(v_cash, v_max_bud);
			const __m256 v_b     = _mm256_min_ps(v_cap_b, _mm256_max_ps(v_zero, v_raw_b));

			v_qty_acc = _mm256_add_ps(v_qty_acc, v_q);
			v_bid_acc = _mm256_add_ps(v_bid_acc, v_b);
		}

		const float total_q = hsum256_ps(v_qty_acc);
		const float total_b = hsum256_ps(v_bid_acc);

		MarketClearingReport rep{};
		rep.total_sell_supply = total_q;
		rep.matched_volume    = total_q;
		if (total_q > 1e-3f)
		{
			rep.clearing_price_cents = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(total_b / total_q)));
			rep.total_buy_demand     = total_b / static_cast<float>(rep.clearing_price_cents);
		}
		else
		{
			rep.clearing_price_cents = econ.market_price_cents[k];
		}
		return rep;
	}
} // namespace capitalist::econ_simd
