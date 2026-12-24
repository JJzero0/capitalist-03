#include "MiniEconomySoA_SIMD.h"
#include <iostream>
#include <iomanip>
#include <chrono>
#include <random>

using namespace capitalist::econ_simd;

static int tests_run = 0;
static int tests_passed = 0;

void check(bool cond, const char* msg)
{
	++tests_run;
	if (cond) ++tests_passed;
	else std::cerr << "[FAIL] " << msg << "\n";
}

void init_populations(std::size_t n, std::vector<AgentAoS>& aos, EconomySoA& soa)
{
	std::mt19937 rng(42);
	std::uniform_real_distribution<float> uni01(0.0f, 1.0f);

	aos.resize(n);
	soa.resize(n);

	for (std::size_t i = 0; i < n; ++i)
	{
		// Specialize agents:
		// 0..24%: Apple Orchardists
		// 25..49%: Orange Grove Farmers
		// 50..74%: Grain Farmers
		// 75..99%: Toolsmiths
		const std::size_t role = i % 4;
		const std::int64_t cash = 10000 + static_cast<std::int64_t>((i % 20) * 1500);

		aos[i].cash_cents = cash;
		soa.cash_cents[i] = cash;

		for (std::size_t k = 0; k < kNumGoods; ++k)
		{
			const float inv_val = (k == role) ? (25.0f + 10.0f * uni01(rng)) : (1.5f + 2.0f * uni01(rng));
			const float alpha   = (k == Good_Apples) ? 1.4f : ((k == Good_Oranges) ? 1.2f : ((k == Good_Grain) ? 1.0f : 0.7f));
			const float beta    = 0.05f + 0.03f * uni01(rng);
			const float gamma   = (k == Good_Tools) ? 0.1f : (1.0f + 0.5f * static_cast<float>(k == 0));
			const float skill   = (k == role) ? (3.8f + 0.8f * uni01(rng)) : 0.15f;

			aos[i].inv[k]               = inv_val;
			aos[i].pref_alpha[k]        = alpha;
			aos[i].satiation_beta[k]    = beta;
			aos[i].subsistence_gamma[k] = gamma;
			aos[i].prod_skill[k]        = skill;

			soa.inv[k][i]               = inv_val;
			soa.pref_alpha[k][i]        = alpha;
			soa.satiation_beta[k][i]    = beta;
			soa.subsistence_gamma[k][i] = gamma;
			soa.prod_skill[k][i]        = skill;
		}
	}
}

std::int64_t sum_cash_cents(const EconomySoA& soa)
{
	std::int64_t total = 0;
	for (std::size_t i = 0; i < soa.count; ++i)
	{
		total += soa.cash_cents[i];
	}
	return total;
}

void run_scale_benchmark(std::size_t n_agents, int iterations)
{
	std::vector<AgentAoS> aos;
	EconomySoA soa;
	init_populations(n_agents, aos, soa);

	// Warmup
	evaluate_reservations_aos_scalar(aos);
	evaluate_reservations_soa_avx2(soa);

	// 1. Benchmark Reservation Price / Marginal Utility Evaluation
	auto t0 = std::chrono::high_resolution_clock::now();
	for (int it = 0; it < iterations; ++it)
	{
		evaluate_reservations_aos_scalar(aos);
	}
	auto t1 = std::chrono::high_resolution_clock::now();
	const double aos_res_us = std::chrono::duration<double, std::micro>(t1 - t0).count() / iterations;

	auto t2 = std::chrono::high_resolution_clock::now();
	for (int it = 0; it < iterations; ++it)
	{
		evaluate_reservations_soa_avx2(soa);
	}
	auto t3 = std::chrono::high_resolution_clock::now();
	const double soa_res_us = std::chrono::duration<double, std::micro>(t3 - t2).count() / iterations;

	// 2. Benchmark 16-Step Excess Demand Bisection across all 4 Goods (64 full passes over N agents!)
	float dummy_buy = 0.0f, dummy_sell = 0.0f;
	auto t4 = std::chrono::high_resolution_clock::now();
	for (int it = 0; it < iterations; ++it)
	{
		for (std::size_t k = 0; k < kNumGoods; ++k)
		{
			float lo = 5.0f, hi = 5000.0f;
			for (int step = 0; step < 16; ++step)
			{
				float mid = 0.5f * (lo + hi);
				evaluate_demand_supply_aos_scalar(aos, k, mid, dummy_buy, dummy_sell);
				if (dummy_buy > dummy_sell) lo = mid;
				else hi = mid;
			}
		}
	}
	auto t5 = std::chrono::high_resolution_clock::now();
	const double aos_clear_us = std::chrono::duration<double, std::micro>(t5 - t4).count() / iterations;

	auto t6 = std::chrono::high_resolution_clock::now();
	for (int it = 0; it < iterations; ++it)
	{
		for (std::size_t k = 0; k < kNumGoods; ++k)
		{
			clear_market_bisection_avx2(soa, k, false);
		}
	}
	auto t7 = std::chrono::high_resolution_clock::now();
	const double soa_clear_us = std::chrono::duration<double, std::micro>(t7 - t6).count() / iterations;

	// 3. Benchmark Single-Pass Shapley-Shubik Trading Post Clearing (4 Goods = 4 Sweeps)
	auto t8 = std::chrono::high_resolution_clock::now();
	for (int it = 0; it < iterations; ++it)
	{
		for (std::size_t k = 0; k < kNumGoods; ++k)
		{
			clear_market_shapley_shubik_avx2(soa, k);
		}
	}
	auto t9 = std::chrono::high_resolution_clock::now();
	const double soa_shapley_us = std::chrono::duration<double, std::micro>(t9 - t8).count() / iterations;

	// 4. Benchmark Primitive Bilateral Barter ("Apples for Oranges", N/2 pairs)
	auto t10 = std::chrono::high_resolution_clock::now();
	BarterRoundSummary b_sum{};
	for (int it = 0; it < iterations; ++it)
	{
		b_sum = barter_apples_for_oranges_avx2(soa);
	}
	auto t11 = std::chrono::high_resolution_clock::now();
	const double soa_barter_us = std::chrono::duration<double, std::micro>(t11 - t10).count() / iterations;

	std::cout << "--------------------------------------------------------------------------\n";
	std::cout << "Population N = " << n_agents << " agents (" << kNumGoods << " commodities)\n";
	std::cout << std::fixed << std::setprecision(2);
	std::cout << "  [Kernel 1: Utility & Reservation Prices]\n";
	std::cout << "    AoS Scalar (std::exp):       " << std::setw(9) << aos_res_us << " us\n";
	std::cout << "    SoA + AVX2 Branchless:       " << std::setw(9) << soa_res_us << " us  --> "
			  << (aos_res_us / std::max(0.001, soa_res_us)) << "x FASTER\n";
	std::cout << "  [Kernel 2: 16-Step Walrasian Bisection (4 Goods = 64 Sweeps)]\n";
	std::cout << "    AoS Scalar:                  " << std::setw(9) << aos_clear_us << " us\n";
	std::cout << "    SoA + AVX2 Branchless:       " << std::setw(9) << soa_clear_us << " us  --> "
			  << (aos_clear_us / std::max(0.001, soa_clear_us)) << "x FASTER\n";
	std::cout << "  [Kernel 3: 1-Pass Shapley-Shubik Trading Post (4 Goods = 4 Sweeps)]\n";
	std::cout << "    SoA + AVX2 Single-Pass:      " << std::setw(9) << soa_shapley_us << " us  --> "
			  << (aos_clear_us / std::max(0.001, soa_shapley_us)) << "x vs AoS Bisection!\n";
	std::cout << "  [Kernel 4: Edgeworth Bilateral Barter (Apples <-> Oranges, " << (n_agents / 2) << " pairs)]\n";
	std::cout << "    SoA + AVX2 Geometric-MRS:    " << std::setw(9) << soa_barter_us << " us  (Mean Rate: "
			  << b_sum.mean_exchange_rate_oranges_per_apple << " Oranges/Apple)\n";
}

int main()
{
	std::cout << "==========================================================================\n";
	std::cout << "CAPITALIST 03 — Mini-Economy SoA + AVX2 SIMD Benchmark & Verification\n";
	std::cout << "==========================================================================\n";

	// 1. Verify Multi-Day Economic Simulation & Strict Double-Entry Conservation
	{
		std::vector<AgentAoS> dummy_aos;
		EconomySoA econ;
		init_populations(4096, dummy_aos, econ);

		const std::int64_t initial_money_cents = sum_cash_cents(econ);
		check(initial_money_cents > 0, "Initial total cash > 0");

		for (int day = 1; day <= 60; ++day)
		{
			step_production_and_consumption_avx2(econ);
			evaluate_reservations_soa_avx2(econ);
			for (std::size_t k = 0; k < kNumGoods; ++k)
			{
				clear_market_bisection_avx2(econ, k, true);
			}
		}

		const std::int64_t final_money_cents = sum_cash_cents(econ);
		check(final_money_cents == initial_money_cents,
			  "Strict Double-Entry Conservation: 0 cents drift across 60 days x 4 markets x 4,096 agents!");

		std::cout << "\n60-Day Equilibrium Prices (4,096 Specialized Agents):\n";
		for (std::size_t k = 0; k < kNumGoods; ++k)
		{
			check(econ.market_price_cents[k] > 0, "Equilibrium price > 0 cents");
			std::cout << "  - " << std::left << std::setw(10) << get_good_name(k)
					  << ": $" << std::fixed << std::setprecision(2) << (econ.market_price_cents[k] / 100.0)
					  << "  (Daily Cleared Vol: " << std::setprecision(1) << econ.last_cleared_volume[k] << " units)\n";
		}
		std::cout << "  - Total World Cash Initial: " << initial_money_cents << " cents\n";
		std::cout << "  - Total World Cash Day 60 : " << final_money_cents << " cents (Drift: "
				  << (final_money_cents - initial_money_cents) << " cents)\n\n";
	}

	// 2. Run Hardware Benchmarks across N = 1,024, 16,384, and 65,536 agents
	run_scale_benchmark(1024, 200);
	run_scale_benchmark(16384, 50);
	run_scale_benchmark(65536, 20);

	std::cout << "--------------------------------------------------------------------------\n";
	std::cout << "Verification Assertions: " << tests_passed << " / " << tests_run << " passed.\n";
	return (tests_passed == tests_run) ? 0 : 1;
}
