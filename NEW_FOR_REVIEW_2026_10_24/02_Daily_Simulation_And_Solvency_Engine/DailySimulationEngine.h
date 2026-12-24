#pragma once
// ============================================================================
// CAPITALIST 03 — Daily Simulation Engine:
//   1. Multi-Leg Weighted Transaction Creation & Order-Independent Execution
//   2. Double-Entry Bank Deposit Interest Accrual & Maturity
//   3. 1-Day Solvency Gate, End-of-Day Flow Projection & Day-2 Bankruptcy
//
// Plugs directly into Simulation::advance_game_day() in Project/src/simulation/Simulation.cpp
// ============================================================================

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <limits>
#include <algorithm>

#if defined(_MSC_VER) && defined(_M_X64)
#include <intrin.h>
#endif

#if __has_include("SimulationTypes.h")
#include "SimulationTypes.h"
#include "Simulation.h"
#include "Bank.h"
#elif __has_include("../../Project/src/simulation/SimulationTypes.h")
#include "../../Project/src/simulation/SimulationTypes.h"
#include "../../Project/src/simulation/Simulation.h"
#include "../../Project/src/simulation/Bank.h"
#else
#include "src/simulation/SimulationTypes.h"
#include "src/simulation/Simulation.h"
#include "src/simulation/Bank.h"
#endif

namespace capitalist
{
	inline constexpr std::int64_t SECONDS_PER_DAY = detail::kSecondsPerDay;
	// ------------------------------------------------------------------------
	// Overflow-safe 64-bit unsigned multiply-divide: floor((a * b) / d)
	// Used for exact multi-leg transaction weight splitting without overflow.
	// ------------------------------------------------------------------------
	inline std::uint64_t mul_div_u64(std::uint64_t a, std::uint64_t b, std::uint64_t d)
	{
		if (d == 0) return 0;
#if defined(__SIZEOF_INT128__)
		unsigned __int128 prod = static_cast<unsigned __int128>(a) * static_cast<unsigned __int128>(b);
		return static_cast<std::uint64_t>(prod / static_cast<unsigned __int128>(d));
#elif defined(_MSC_VER) && defined(_M_X64)
		std::uint64_t high = 0;
		std::uint64_t low = _umul128(a, b, &high);
		if (high == 0)
		{
			return low / d;
		}
		std::uint64_t rem = 0;
		return _udiv128(high, low, d, &rem);
#else
		// Portable exact fallback using quotient/remainder decomposition
		std::uint64_t q_a = a / d;
		std::uint64_t r_a = a % d;
		std::uint64_t q_b = b / d;
		std::uint64_t r_b = b % d;
		return q_a * b + r_a * q_b + (r_a * r_b) / d;
#endif
	}

	// ------------------------------------------------------------------------
	// 1. Multi-Leg Transaction Weight Resolution & Order Management
	//    - Splits total_amount_cents across legs proportionally to leg.weight
	//    - Assigns any integer remainder cents deterministically to the leg
	//      with the highest weight (tie-broken by first index).
	// ------------------------------------------------------------------------
	inline bool resolve_transaction_legs(std::int64_t total_amount_cents,
										 std::vector<TransactionLeg>& legs)
	{
		if (total_amount_cents <= 0 || legs.empty())
		{
			return false;
		}

		std::uint64_t weight_sum = 0;
		std::size_t highest_weight_idx = 0;
		std::uint64_t highest_weight = 0;

		for (std::size_t i = 0; i < legs.size(); ++i)
		{
			const std::uint64_t w = legs[i].weight;
			if (w == 0)
			{
				return false; // Every leg must have positive weight
			}
			if (weight_sum > std::numeric_limits<std::uint64_t>::max() - w)
			{
				return false; // Weight sum overflow
			}
			weight_sum += w;

			if (w > highest_weight)
			{
				highest_weight = w;
				highest_weight_idx = i;
			}
		}

		const std::uint64_t total_u64 = static_cast<std::uint64_t>(total_amount_cents);
		std::uint64_t allocated_u64 = 0;

		for (std::size_t i = 0; i < legs.size(); ++i)
		{
			const std::uint64_t share = mul_div_u64(total_u64, legs[i].weight, weight_sum);
			legs[i].resolved_cents = static_cast<std::int64_t>(share);
			allocated_u64 += share;
		}

		const std::uint64_t remainder_u64 = total_u64 - allocated_u64;
		if (remainder_u64 > 0)
		{
			legs[highest_weight_idx].resolved_cents += static_cast<std::int64_t>(remainder_u64);
		}

		return true;
	}

	inline std::size_t resolve_transaction_index(const TransactionStore& tx_store, TransactionId tx_id)
	{
		if (tx_id.generation == 0)
		{
			return kInvalidIndex;
		}
		if (tx_id.slot >= static_cast<std::uint64_t>(tx_store.generations.size()))
		{
			return kInvalidIndex;
		}
		const std::size_t slot_index = static_cast<std::size_t>(tx_id.slot);
		if (tx_store.generations[slot_index] != tx_id.generation)
		{
			return kInvalidIndex;
		}
		const std::size_t index = tx_store.slot_to_index[slot_index];
		if (index == kInvalidIndex || index >= tx_store.orders.size())
		{
			return kInvalidIndex;
		}
		if (tx_store.index_to_slot[index] != tx_id.slot)
		{
			return kInvalidIndex;
		}
		return index;
	}

	// Creates a scheduled multi-leg transaction order.
	// By default, transactions created on Day N execute on Day N+1 (delay_days = 1)
	// and validate that each sender has enough balance at creation time when
	// require_sender_funds_at_creation == true.
	inline TransactionId create_transaction_order(
		WorldState& world,
		const std::string& public_id,
		std::int64_t total_amount_cents,
		std::vector<TransactionLeg> from_legs,
		std::vector<TransactionLeg> to_legs,
		std::int64_t execute_unix_time,
		bool require_sender_funds_at_creation = true)
	{
		TransactionStore& ts = world.transactions;

		if (public_id.empty() || total_amount_cents <= 0)
		{
			return TransactionId{};
		}

		// Public IDs are reserved forever
		if (ts.public_id_to_transaction.find(public_id) != ts.public_id_to_transaction.end())
		{
			return TransactionId{};
		}

		if (!resolve_transaction_legs(total_amount_cents, from_legs) ||
			!resolve_transaction_legs(total_amount_cents, to_legs))
		{
			return TransactionId{};
		}

		// Validate all sender entities and check available funds if required
		for (const auto& leg : from_legs)
		{
			const std::size_t idx = resolve_entity_index(world.entities, leg.entity);
			if (idx == kInvalidIndex)
			{
				return TransactionId{};
			}
			if (require_sender_funds_at_creation && world.entities.balances_cents[idx] < leg.resolved_cents)
			{
				return TransactionId{};
			}
		}

		// Validate all recipient entities
		for (const auto& leg : to_legs)
		{
			const std::size_t idx = resolve_entity_index(world.entities, leg.entity);
			if (idx == kInvalidIndex)
			{
				return TransactionId{};
			}
		}

		std::uint64_t slot = 0;
		std::uint64_t generation = 1;

		if (!ts.free_slots.empty())
		{
			slot = ts.free_slots.back();
			ts.free_slots.pop_back();

			const std::size_t slot_index = static_cast<std::size_t>(slot);
			if (ts.generations[slot_index] == std::numeric_limits<std::uint64_t>::max())
			{
				return TransactionId{};
			}
			ts.generations[slot_index] += 1;
			generation = ts.generations[slot_index];
		}
		else
		{
			slot = static_cast<std::uint64_t>(ts.generations.size());
			ts.generations.push_back(generation);
			ts.slot_to_index.push_back(kInvalidIndex);
		}

		const TransactionId tx_id{ slot, generation };

		TransactionOrder order;
		order.self = tx_id;
		order.id = public_id;
		order.total_amount_cents = total_amount_cents;
		order.created_unix_time = world.game_date.unix_time;
		order.execute_unix_time = execute_unix_time;
		order.executed_unix_time = 0;
		order.from = std::move(from_legs);
		order.to = std::move(to_legs);
		order.status = TransactionStatus::Pending;

		std::size_t index = 0;
		if (!ts.free_indices.empty())
		{
			index = ts.free_indices.back();
			ts.free_indices.pop_back();
			ts.orders[index] = std::move(order);
			ts.index_to_slot[index] = slot;
		}
		else
		{
			index = ts.orders.size();
			ts.orders.push_back(std::move(order));
			ts.index_to_slot.push_back(slot);
		}

		ts.slot_to_index[static_cast<std::size_t>(slot)] = index;
		ts.public_id_to_transaction[public_id] = tx_id;

		return tx_id;
	}

	// Convenience helper for standard Day N -> Day N+1 transaction creation
	inline TransactionId schedule_next_day_transaction(
		WorldState& world,
		const std::string& public_id,
		std::int64_t total_amount_cents,
		std::vector<TransactionLeg> from_legs,
		std::vector<TransactionLeg> to_legs,
		bool require_sender_funds_at_creation = true)
	{
		return create_transaction_order(
			world,
			public_id,
			total_amount_cents,
			std::move(from_legs),
			std::move(to_legs),
			world.game_date.unix_time + SECONDS_PER_DAY,
			require_sender_funds_at_creation);
	}

	// Executes all pending transactions whose execute_unix_time <= world.game_date.unix_time.
	// Order-independent: computes all entity balance deltas in a batch vector first,
	// verifies strict double-entry conservation (sum of deltas == 0), and applies atomically.
	struct TransactionBatchResult
	{
		int executed_count = 0;
		int cancelled_count = 0;
		std::int64_t total_volume_cents = 0;
	};

	inline TransactionBatchResult execute_due_transactions(WorldState& world)
	{
		TransactionBatchResult result{};
		const std::size_t num_entities = world.entities.ids.size();
		std::vector<std::int64_t> net_deltas(num_entities, 0);

		for (auto& order : world.transactions.orders)
		{
			if (order.status != TransactionStatus::Pending)
			{
				continue;
			}
			if (order.execute_unix_time > world.game_date.unix_time)
			{
				continue;
			}

			// Verify all participating entities are still active
			bool all_active = true;
			std::int64_t from_sum = 0;
			std::int64_t to_sum = 0;

			for (const auto& leg : order.from)
			{
				if (resolve_entity_index(world.entities, leg.entity) == kInvalidIndex)
				{
					all_active = false;
					break;
				}
				from_sum += leg.resolved_cents;
			}
			if (all_active)
			{
				for (const auto& leg : order.to)
				{
					if (resolve_entity_index(world.entities, leg.entity) == kInvalidIndex)
					{
						all_active = false;
						break;
					}
					to_sum += leg.resolved_cents;
				}
			}

			// Double-entry invariant check
			if (!all_active || from_sum != order.total_amount_cents || to_sum != order.total_amount_cents)
			{
				order.status = TransactionStatus::Cancelled;
				result.cancelled_count += 1;
				continue;
			}

			for (const auto& leg : order.from)
			{
				const std::size_t idx = resolve_entity_index(world.entities, leg.entity);
				net_deltas[idx] -= leg.resolved_cents;
			}
			for (const auto& leg : order.to)
			{
				const std::size_t idx = resolve_entity_index(world.entities, leg.entity);
				net_deltas[idx] += leg.resolved_cents;
			}

			order.status = TransactionStatus::Executed;
			order.executed_unix_time = world.game_date.unix_time;
			result.executed_count += 1;
			result.total_volume_cents += order.total_amount_cents;
		}

		// Apply accumulated batch deltas atomically (order-independent!)
		for (std::size_t i = 0; i < num_entities; ++i)
		{
			if (net_deltas[i] != 0)
			{
				world.entities.balances_cents[i] += net_deltas[i];
			}
		}

		return result;
	}

	// ------------------------------------------------------------------------
	// 2. Daily Bank Deposit Interest & Maturity System
	//    - Double-entry conservation:
	//      * Opening a funded deposit transfers principal_cents from depositor to bank
	//      * Daily interest is paid by holder_entity (bank) to depositor_entity
	//        (or compounded into principal_cents while debiting holder_entity)
	//      * At maturity_unix_time, principal_cents is returned from bank to depositor
	// ------------------------------------------------------------------------
	inline DepositId open_funded_deposit(
		WorldState& world,
		const std::string& public_id,
		EntityId depositor_entity,
		EntityId bank_entity,
		std::int64_t principal_cents,
		int interest_rate_bp,
		std::int64_t maturity_unix_time,
		bool compounding = false)
	{
		const std::size_t depositor_idx = resolve_entity_index(world.entities, depositor_entity);
		const std::size_t bank_idx = resolve_entity_index(world.entities, bank_entity);
		if (depositor_idx == kInvalidIndex || bank_idx == kInvalidIndex)
		{
			return DepositId{};
		}
		if (principal_cents <= 0 || world.entities.balances_cents[depositor_idx] < principal_cents)
		{
			return DepositId{};
		}

		const DepositId dep_id = create_deposit(
			world,
			public_id,
			depositor_entity,
			bank_entity,
			principal_cents,
			interest_rate_bp,
			world.game_date.unix_time,
			maturity_unix_time);

		const std::size_t dep_idx = resolve_deposit_index(world.deposits, dep_id);
		if (dep_idx == kInvalidIndex)
		{
			return DepositId{};
		}

		world.deposits.items[dep_idx].compounding = compounding;

		// Double-entry transfer of principal from depositor to bank reserves
		world.entities.balances_cents[depositor_idx] -= principal_cents;
		world.entities.balances_cents[bank_idx] += principal_cents;

		return dep_id;
	}

	struct DailyDepositReport
	{
		int interest_payments_count = 0;
		std::int64_t total_interest_paid_cents = 0;
		int matured_deposits_count = 0;
		std::int64_t total_matured_principal_cents = 0;
	};

	inline DailyDepositReport process_daily_deposits(WorldState& world)
	{
		DailyDepositReport report{};

		for (std::size_t i = 0; i < world.deposits.items.size(); ++i)
		{
			Deposit& dep = world.deposits.items[i];
			if (!dep.active)
			{
				continue;
			}

			const std::size_t depositor_idx = resolve_entity_index(world.entities, dep.depositor_entity);
			const std::size_t bank_idx = resolve_entity_index(world.entities, dep.holder_entity);
			if (depositor_idx == kInvalidIndex || bank_idx == kInvalidIndex)
			{
				continue;
			}

			// 1. Daily interest calculation: floor((principal_cents * interest_rate_bp) / (10000 * 365))
			if (dep.interest_rate_bp > 0 && dep.principal_cents > 0)
			{
				const std::uint64_t daily_interest_u64 = mul_div_u64(
					static_cast<std::uint64_t>(dep.principal_cents),
					static_cast<std::uint64_t>(dep.interest_rate_bp),
					10000ULL * 365ULL);

				const std::int64_t daily_interest = static_cast<std::int64_t>(daily_interest_u64);
				if (daily_interest > 0)
				{
					if (dep.compounding)
					{
						// Compounding: bank owes more principal; when matured, bank returns full compounded principal
						dep.principal_cents += daily_interest;
					}
					else
					{
						// Non-compounding: bank pays daily interest directly from bank balance to depositor balance
						world.entities.balances_cents[bank_idx] -= daily_interest;
						world.entities.balances_cents[depositor_idx] += daily_interest;
					}
					report.interest_payments_count += 1;
					report.total_interest_paid_cents += daily_interest;
				}
			}

			// 2. Check maturity (note: unix_time before 1970 is negative, so compare against created_unix_time)
			if (dep.maturity_unix_time > dep.created_unix_time && world.game_date.unix_time >= dep.maturity_unix_time)
			{
				const std::int64_t principal = dep.principal_cents;
				world.entities.balances_cents[bank_idx] -= principal;
				world.entities.balances_cents[depositor_idx] += principal;

				close_deposit(world, dep.self);
				report.matured_deposits_count += 1;
				report.total_matured_principal_cents += principal;
			}
		}

		return report;
	}

	// ------------------------------------------------------------------------
	// 3. 1-Day Solvency Gate & Day-2 Bankruptcy System
	//    Design Rules:
	//    - An entity is allowed to stay negative for 1 day (Day 1 Warning).
	//    - When an entity goes negative on Day 1, the engine projects tomorrow's
	//      end-of-day balance:
	//        projected_balance = current_balance + tomorrow_inflows - tomorrow_outflows
	//      and emits a SolvencyAlert (so the UI can pause and warn the player).
	//    - Remaining negative for 2 consecutive days is FORBIDDEN: at the end of
	//      Day 2 while still negative, the entity defaults/goes bankrupt, its
	//      pending outgoing transactions are cancelled, and the entity is deactivated.
	// ------------------------------------------------------------------------
	enum class SolvencyState
	{
		Solvent,
		Day1NegativeRecoverable,
		Day1NegativeProjectedDefault,
		Day2Bankrupt
	};

	struct SolvencyAlert
	{
		EntityId entity;
		std::string public_id;
		SolvencyState state = SolvencyState::Solvent;
		int consecutive_negative_days = 0;
		std::int64_t current_balance_cents = 0;
		std::int64_t tomorrow_inflows_cents = 0;
		std::int64_t tomorrow_outflows_cents = 0;
		std::int64_t projected_end_of_tomorrow_cents = 0;
		bool should_pause_clock = false;
	};

	struct SolvencyTracker
	{
		// Indexed by EntityId.slot
		std::vector<int> slot_consecutive_negative_days;
		std::vector<std::uint64_t> slot_generations;

		int get_negative_days(EntityId entity) const
		{
			const std::size_t s = static_cast<std::size_t>(entity.slot);
			if (s >= slot_consecutive_negative_days.size() || slot_generations[s] != entity.generation)
			{
				return 0;
			}
			return slot_consecutive_negative_days[s];
		}

		void set_negative_days(EntityId entity, int days)
		{
			const std::size_t s = static_cast<std::size_t>(entity.slot);
			if (s >= slot_consecutive_negative_days.size())
			{
				slot_consecutive_negative_days.resize(s + 1, 0);
				slot_generations.resize(s + 1, 0);
			}
			slot_generations[s] = entity.generation;
			slot_consecutive_negative_days[s] = days;
		}
	};

	inline void compute_tomorrow_scheduled_flows(
		const WorldState& world,
		EntityId entity,
		std::int64_t& out_inflows_cents,
		std::int64_t& out_outflows_cents)
	{
		out_inflows_cents = 0;
		out_outflows_cents = 0;

		const std::int64_t tomorrow_cutoff = world.game_date.unix_time + SECONDS_PER_DAY;

		for (const auto& order : world.transactions.orders)
		{
			if (order.status != TransactionStatus::Pending)
			{
				continue;
			}
			if (order.execute_unix_time > tomorrow_cutoff)
			{
				continue;
			}

			for (const auto& leg : order.from)
			{
				if (leg.entity == entity)
				{
					out_outflows_cents += leg.resolved_cents;
				}
			}
			for (const auto& leg : order.to)
			{
				if (leg.entity == entity)
				{
					out_inflows_cents += leg.resolved_cents;
				}
			}
		}
	}

	inline std::vector<SolvencyAlert> evaluate_daily_solvency_gate(
		Simulation& sim,
		SolvencyTracker& tracker)
	{
		std::vector<SolvencyAlert> alerts;
		WorldState& world = sim.world;

		for (std::size_t i = 0; i < world.entities.ids.size(); ++i)
		{
			if (!world.entities.active[i])
			{
				continue;
			}

			const std::uint64_t slot = world.entities.index_to_slot[i];
			const std::uint64_t gen = world.entities.generations[static_cast<std::size_t>(slot)];
			const EntityId entity{ slot, gen };
			const std::int64_t balance = world.entities.balances_cents[i];

			if (balance >= 0)
			{
				tracker.set_negative_days(entity, 0);
				continue;
			}

			// Entity is negative today
			const int neg_days = tracker.get_negative_days(entity) + 1;
			tracker.set_negative_days(entity, neg_days);

			std::int64_t inflows = 0;
			std::int64_t outflows = 0;
			compute_tomorrow_scheduled_flows(world, entity, inflows, outflows);
			const std::int64_t projected = balance + inflows - outflows;

			SolvencyAlert alert;
			alert.entity = entity;
			alert.public_id = world.entities.ids[i];
			alert.consecutive_negative_days = neg_days;
			alert.current_balance_cents = balance;
			alert.tomorrow_inflows_cents = inflows;
			alert.tomorrow_outflows_cents = outflows;
			alert.projected_end_of_tomorrow_cents = projected;

			if (neg_days == 1)
			{
				// Allowed for 1 day; check if tomorrow's scheduled flows recover balance >= 0
				if (projected >= 0)
				{
					alert.state = SolvencyState::Day1NegativeRecoverable;
					alert.should_pause_clock = false;
				}
				else
				{
					alert.state = SolvencyState::Day1NegativeProjectedDefault;
					alert.should_pause_clock = true; // Pause & warn player!
				}
			}
			else
			{
				// Day 2 consecutive negative is FORBIDDEN -> Bankruptcy & deactivation
				alert.state = SolvencyState::Day2Bankrupt;
				alert.should_pause_clock = true;

				// Cancel all pending outgoing transactions involving this bankrupt entity
				for (auto& order : world.transactions.orders)
				{
					if (order.status != TransactionStatus::Pending)
					{
						continue;
					}
					for (const auto& leg : order.from)
					{
						if (leg.entity == entity)
						{
							order.status = TransactionStatus::Cancelled;
							break;
						}
					}
				}

				sim.deactivate_entity(entity);
			}

			alerts.push_back(std::move(alert));
		}

		return alerts;
	}

	// ------------------------------------------------------------------------
	// Complete Daily Tick Pipeline (Replaces the 3 TODOs in Simulation::advance_game_day)
	// ------------------------------------------------------------------------
	struct DailyTickSummary
	{
		std::int64_t new_unix_time = 0;
		DailyDepositReport deposit_report;
		TransactionBatchResult transaction_report;
		std::vector<SolvencyAlert> solvency_alerts;
		bool pause_requested = false;
	};

	inline DailyTickSummary advance_game_day_complete(Simulation& sim, SolvencyTracker& solvency_tracker)
	{
		DailyTickSummary summary{};

		// 1. Advance calendar day
		sim.world.game_date.advance_day();
		summary.new_unix_time = sim.world.game_date.unix_time;

		// 2. Daily systems (bank deposit interest & maturity)
		summary.deposit_report = process_daily_deposits(sim.world);

		// 3. Transaction execution (order-independent batch delta application)
		summary.transaction_report = execute_due_transactions(sim.world);

		// 4. Solvency / bankruptcy gate (1-day negative grace + projection, 2-day default)
		summary.solvency_alerts = evaluate_daily_solvency_gate(sim, solvency_tracker);
		for (const auto& a : summary.solvency_alerts)
		{
			if (a.should_pause_clock)
			{
				summary.pause_requested = true;
				break;
			}
		}

		return summary;
	}
} // namespace capitalist
