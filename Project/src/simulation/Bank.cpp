#include "src/simulation/Bank.h"

#include <limits>

namespace capitalist
{
bool is_bank_entity(const BankStore& banks, EntityId entity)
{
	for (std::size_t i = 0; i < banks.entity_ids.size(); ++i)
	{
		if (banks.entity_ids[i] == entity)
		{
			return true;
		}
	}

	return false;
}

bool add_bank_role(WorldState& world,
				   EntityId entity,
				   int deposit_interest_bp)
{
	const std::size_t entity_index = resolve_entity_index(world.entities, entity);
	if (entity_index == kInvalidIndex)
	{
		return false;
	}

	if (world.entities.types[entity_index] != EntityType::Company)
	{
		return false;
	}

	if (is_bank_entity(world.banks, entity))
	{
		return false;
	}

	world.banks.entity_ids.push_back(entity);
	world.banks.deposit_interest_bp.push_back(deposit_interest_bp);
	return true;
}

bool remove_bank_role(WorldState& world, EntityId entity)
{
	BankStore& bs = world.banks;

	for (std::size_t i = 0; i < bs.entity_ids.size(); ++i)
	{
		if (bs.entity_ids[i] == entity)
		{
			const std::size_t last = bs.entity_ids.size() - 1;

			bs.entity_ids[i] = bs.entity_ids[last];
			bs.deposit_interest_bp[i] = bs.deposit_interest_bp[last];

			bs.entity_ids.pop_back();
			bs.deposit_interest_bp.pop_back();

			return true;
		}
	}

	return false;
}

DepositId create_deposit(WorldState& world,
						 const std::string& public_id,
						 EntityId depositor_entity,
						 EntityId bank_entity,
						 std::int64_t principal_cents,
						 int interest_rate_bp,
						 std::int64_t created_unix_time,
						 std::int64_t maturity_unix_time)
{
	DepositStore& ds = world.deposits;

	if (public_id.empty())
	{
		return DepositId{};
	}

	// Public deposit IDs are reserved forever.
	if (ds.public_id_to_deposit.find(public_id) != ds.public_id_to_deposit.end())
	{
		return DepositId{};
	}

	if (principal_cents <= 0)
	{
		return DepositId{};
	}

	const std::size_t depositor_index = resolve_entity_index(world.entities, depositor_entity);
	if (depositor_index == kInvalidIndex)
	{
		return DepositId{};
	}

	const std::size_t bank_index = resolve_entity_index(world.entities, bank_entity);
	if (bank_index == kInvalidIndex)
	{
		return DepositId{};
	}

	if (!is_bank_entity(world.banks, bank_entity))
	{
		return DepositId{};
	}

	std::uint64_t slot = 0;
	std::uint64_t generation = 1;

	if (!ds.free_slots.empty())
	{
		slot = ds.free_slots.back();
		ds.free_slots.pop_back();

		const std::size_t slot_index = static_cast<std::size_t>(slot);
		if (ds.generations[slot_index] == std::numeric_limits<std::uint64_t>::max())
		{
			return DepositId{};
		}

		ds.generations[slot_index] += 1;
		generation = ds.generations[slot_index];
	}
	else
	{
		slot = static_cast<std::uint64_t>(ds.generations.size());

		ds.generations.push_back(generation);
		ds.slot_to_index.push_back(kInvalidIndex);
	}

	const DepositId deposit{ slot, generation };

	Deposit item;
	item.self = deposit;
	item.id = public_id;
	item.depositor_entity = depositor_entity;
	item.holder_entity = bank_entity;
	item.principal_cents = principal_cents;
	item.interest_rate_bp = interest_rate_bp;
	item.created_unix_time = created_unix_time;
	item.maturity_unix_time = maturity_unix_time;
	item.active = true;

	std::size_t index = 0;
	if (!ds.free_indices.empty())
	{
		index = ds.free_indices.back();
		ds.free_indices.pop_back();

		ds.items[index] = item;
		ds.index_to_slot[index] = slot;
	}
	else
	{
		index = ds.items.size();

		ds.items.push_back(item);
		ds.index_to_slot.push_back(slot);
	}

	ds.slot_to_index[static_cast<std::size_t>(slot)] = index;
	ds.public_id_to_deposit[public_id] = deposit;

	return deposit;
}

bool close_deposit(WorldState& world, DepositId deposit)
{
	DepositStore& ds = world.deposits;

	const std::size_t deposit_index = resolve_deposit_index(ds, deposit);
	if (deposit_index == kInvalidIndex)
	{
		return false;
	}

	ds.items[deposit_index].active = false;
	ds.slot_to_index[static_cast<std::size_t>(deposit.slot)] = kInvalidIndex;

	ds.free_slots.push_back(deposit.slot);
	ds.free_indices.push_back(deposit_index);

	return true;
}

DepositId find_deposit(const WorldState& world,
					   const std::string& public_id)
{
	const DepositStore& ds = world.deposits;

	const auto it = ds.public_id_to_deposit.find(public_id);
	if (it == ds.public_id_to_deposit.end())
	{
		return DepositId{};
	}

	return it->second;
}

std::size_t find_deposit_index(const WorldState& world,
							   const std::string& public_id)
{
	return resolve_deposit_index(world.deposits, find_deposit(world, public_id));
}
}
