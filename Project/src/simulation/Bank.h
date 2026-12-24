#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "src/simulation/SimulationTypes.h"

namespace capitalist
{
bool is_bank_entity(const BankStore& banks,
					EntityId entity);

bool add_bank_role(WorldState& world,
				   EntityId entity,
				   int deposit_interest_bp);

bool remove_bank_role(WorldState& world,
					  EntityId entity);

DepositId create_deposit(WorldState& world,
						 const std::string& public_id,
						 EntityId depositor_entity,
						 EntityId bank_entity,
						 std::int64_t principal_cents,
						 int interest_rate_bp,
						 std::int64_t created_unix_time,
						 std::int64_t maturity_unix_time);

bool close_deposit(WorldState& world,
				   DepositId deposit);

DepositId find_deposit(const WorldState& world,
					   const std::string& public_id);

std::size_t find_deposit_index(const WorldState& world,
							   const std::string& public_id);
}
