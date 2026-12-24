#include "DailySimulationEngine.h"
#include <iostream>

using namespace capitalist;

static int tests_run = 0;
static int tests_passed = 0;

void check(bool cond, const char* msg)
{
	++tests_run;
	if (cond)
	{
		++tests_passed;
	}
	else
	{
		std::cerr << "[FAIL] " << msg << "\n";
	}
}

std::int64_t total_world_money(const WorldState& world)
{
	std::int64_t sum = 0;
	for (std::size_t i = 0; i < world.entities.ids.size(); ++i)
	{
		// Even deactivated entities retain their final ledger balance unless transferred
		sum += world.entities.balances_cents[i];
	}
	return sum;
}

int main()
{
	std::cout << "=== Testing DailySimulationEngine.h (Transactions, Deposits & 1-Day Solvency Gate) ===\n";

	// 1. Test multi-leg weight splitting and remainder assignment
	{
		std::vector<TransactionLeg> legs = {
			{ EntityId{0, 1}, 2, 0 },
			{ EntityId{1, 1}, 5, 0 },
			{ EntityId{2, 1}, 2, 0 }
		};
		// Total = 100 cents, weights = 2, 5, 2 (sum = 9).
		// Base shares: floor(200/9)=22, floor(500/9)=55, floor(200/9)=22 -> sum = 99, remainder = 1.
		// Highest weight leg is index 1 (weight 5) -> gets +1 -> 56!
		bool ok = resolve_transaction_legs(100, legs);
		check(ok, "resolve_transaction_legs(100, {2,5,2}) succeeds");
		check(legs[0].resolved_cents == 22 && legs[1].resolved_cents == 56 && legs[2].resolved_cents == 22,
			  "Remainder cent assigned deterministically to highest weight leg (22 + 56 + 22 = 100)");
	}

	// 2. Test full Simulation lifecycle: Double-Entry Conservation, Deposits, Multi-Leg Tx, Solvency Gate
	{
		Simulation sim;
		SolvencyTracker solvency;
		sim.set_game_unix_time(-61375624918LL); // 30/01/0025

		EntityId bank = sim.create_entity(EntityType::Company, "BANK-01", sim.world.game_date.unix_time, 100000000LL); // $1,000,000.00
		EntityId alice = sim.create_entity(EntityType::Individual, "IND-ALICE", sim.world.game_date.unix_time, 5000000LL); // $50,000.00
		EntityId bob = sim.create_entity(EntityType::Individual, "IND-BOB", sim.world.game_date.unix_time, 1000000LL); // $10,000.00
		EntityId corp = sim.create_entity(EntityType::Company, "CORP-STEEL", sim.world.game_date.unix_time, 2000000LL); // $20,000.00

		const std::int64_t initial_money = total_world_money(sim.world);
		check(initial_money == 108000000LL, "Initial total world money is $1,080,000.00 (108,000,000 cents)");

		bool bank_ok = add_bank_role(sim.world, bank, 500); // 5.00% annual interest
		check(bank_ok, "Registered BANK-01 in BankStore");

		// Alice opens a 3-day funded deposit of $36,500.00 (3,650,000 cents) at 10.00% (1000 bp)
		// Daily interest = (3,650,000 * 1000) / (10000 * 365) = 1,000 cents ($10.00/day)
		DepositId dep = open_funded_deposit(
			sim.world,
			"DEP-ALICE-01",
			alice,
			bank,
			3650000LL,
			1000,
			sim.world.game_date.unix_time + 3 * SECONDS_PER_DAY,
			false);
		check(dep.generation != 0, "Alice opened funded deposit DEP-ALICE-01");
		check(total_world_money(sim.world) == initial_money, "Double-entry conserved after opening deposit");

		// Schedule a multi-leg transaction for Day 1: CORP-STEEL pays $5,000.00 split 3:1 to Alice and Bob
		TransactionId tx1 = schedule_next_day_transaction(
			sim.world,
			"TX-PAYROLL-01",
			500000LL,
			{ { corp, 1, 0 } },
			{ { alice, 3, 0 }, { bob, 1, 0 } });
		check(tx1.generation != 0, "Scheduled multi-leg transaction TX-PAYROLL-01");

		// Advance Day 1
		DailyTickSummary day1 = advance_game_day_complete(sim, solvency);
		check(day1.deposit_report.total_interest_paid_cents == 1000LL, "Day 1 deposit interest paid = 1000 cents ($10.00)");
		check(day1.transaction_report.executed_count == 1, "Day 1 executed TX-PAYROLL-01");
		check(total_world_money(sim.world) == initial_money, "Double-entry strictly conserved on Day 1");

		// Advance Day 2 & Day 3 (Deposit matures on Day 3!)
		DailyTickSummary day2 = advance_game_day_complete(sim, solvency);
		DailyTickSummary day3 = advance_game_day_complete(sim, solvency);
		check(day3.deposit_report.matured_deposits_count == 1, "Deposit matured and closed on Day 3");
		check(sim.world.entities.balances_cents[sim.resolve_entity_index(alice)] == 5000000LL + 375000LL + 3000LL,
			  "Alice received full principal back + 3 days interest ($30.00) + $3,750 payroll");
		check(total_world_money(sim.world) == initial_money, "Double-entry strictly conserved after deposit maturity");

		// 3. Test 1-Day Solvency Gate (Recoverable vs Day-2 Bankruptcy)
		// Force Bob into a Day 4 overdraft of -$200.00 via an emergency tax/settlement order,
		// while scheduling a $500.00 inflow for Day 5 so Bob is projected to recover!
		std::size_t bob_idx = sim.resolve_entity_index(bob);
		std::int64_t bob_bal = sim.world.entities.balances_cents[bob_idx];
		create_transaction_order(
			sim.world,
			"TX-BOB-OVERDRAFT",
			bob_bal + 20000LL, // Pushes Bob to -$200.00 on Day 4
			{ { bob, 1, 0 } },
			{ { bank, 1, 0 } },
			sim.world.game_date.unix_time + SECONDS_PER_DAY,
			false); // Allow overdraft creation

		create_transaction_order(
			sim.world,
			"TX-BOB-RECOVERY",
			50000LL, // +$500.00 arriving on Day 5
			{ { corp, 1, 0 } },
			{ { bob, 1, 0 } },
			sim.world.game_date.unix_time + 2 * SECONDS_PER_DAY,
			true);

		DailyTickSummary day4 = advance_game_day_complete(sim, solvency);
		check(day4.solvency_alerts.size() == 1, "Day 4 emitted 1 solvency alert for Bob");
		check(day4.solvency_alerts[0].state == SolvencyState::Day1NegativeRecoverable,
			  "Bob's Day 1 negative balance (-$200) with +$500 tomorrow inflow is classified Day1NegativeRecoverable");
		check(!day4.pause_requested, "Recoverable Day 1 negative does not force emergency pause");

		DailyTickSummary day5 = advance_game_day_complete(sim, solvency);
		check(day5.solvency_alerts.empty(), "Bob recovered on Day 5 (+$300.00 balance), zero solvency alerts");
		check(sim.resolve_entity_index(bob) != kInvalidIndex, "Bob remains active after recovering on Day 2");

		// Now test unrecoverable Day 1 negative -> Day 2 Bankruptcy!
		bob_bal = sim.world.entities.balances_cents[bob_idx];
		create_transaction_order(
			sim.world,
			"TX-BOB-FATAL-DEBT",
			bob_bal + 100000LL, // Pushes Bob to -$1,000.00 on Day 6 with no recovery inflow
			{ { bob, 1, 0 } },
			{ { bank, 1, 0 } },
			sim.world.game_date.unix_time + SECONDS_PER_DAY,
			false);

		DailyTickSummary day6 = advance_game_day_complete(sim, solvency);
		check(day6.solvency_alerts.size() == 1 &&
			  day6.solvency_alerts[0].state == SolvencyState::Day1NegativeProjectedDefault &&
			  day6.pause_requested,
			  "Day 6: Bob is negative with projected default -> triggers Day1NegativeProjectedDefault & pause_requested");
		check(sim.resolve_entity_index(bob) != kInvalidIndex, "Bob is still active on Day 1 of negative balance");

		DailyTickSummary day7 = advance_game_day_complete(sim, solvency);
		check(day7.solvency_alerts.size() == 1 &&
			  day7.solvency_alerts[0].state == SolvencyState::Day2Bankrupt,
			  "Day 7: Bob stayed negative for 2 consecutive days -> Day2Bankrupt!");
		check(sim.resolve_entity_index(bob) == kInvalidIndex, "Bob is deactivated upon Day 2 bankruptcy");
		check(total_world_money(sim.world) == initial_money, "Total world money remains 100% conserved throughout all 7 days");
	}

	std::cout << "Passed " << tests_passed << " / " << tests_run << " assertions.\n";
	return (tests_passed == tests_run) ? 0 : 1;
}
