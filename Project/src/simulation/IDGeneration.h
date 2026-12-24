#pragma once

#include <cstddef>
#include <random>
#include <string>

#include "src/simulation/SimulationTypes.h"

namespace capitalist
{
template <typename ExistsFn>
inline std::string generate_prefixed_id(std::mt19937_64& rng,
										const std::string& prefix,
										ExistsFn exists)
{
	static constexpr char kAlphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
	static constexpr std::size_t kAlphabetSize = sizeof(kAlphabet) - 1;
	static constexpr std::size_t kRandomLength = 12;

	std::uniform_int_distribution<std::size_t> dist(0, kAlphabetSize - 1);

	for (;;)
	{
		std::string id = prefix;
		id.resize(prefix.size() + kRandomLength);

		for (std::size_t i = 0; i < kRandomLength; ++i)
		{
			id[prefix.size() + i] = kAlphabet[dist(rng)];
		}

		if (!exists(id))
		{
			return id;
		}
	}
}

inline std::string generateID(std::mt19937_64& rng, const EntityStore& entities)
{
	return generate_prefixed_id(rng, "", [&](const std::string& id)
	{
		return entities.public_id_to_entity.find(id) != entities.public_id_to_entity.end();
	});
}

inline std::string generateIndID(std::mt19937_64& rng, const EntityStore& entities)
{
	return generate_prefixed_id(rng, "IND-", [&](const std::string& id)
	{
		return entities.public_id_to_entity.find(id) != entities.public_id_to_entity.end();
	});
}

inline std::string generateCorpID(std::mt19937_64& rng, const EntityStore& entities)
{
	return generate_prefixed_id(rng, "CRP-", [&](const std::string& id)
	{
		return entities.public_id_to_entity.find(id) != entities.public_id_to_entity.end();
	});
}

inline std::string generateDepositID(std::mt19937_64& rng, const DepositStore& deposits)
{
	return generate_prefixed_id(rng, "DEP-", [&](const std::string& id)
	{
		return deposits.public_id_to_deposit.find(id) != deposits.public_id_to_deposit.end();
	});
}

inline std::string generateTransactionID(std::mt19937_64& rng, const TransactionStore& transactions)
{
	return generate_prefixed_id(rng, "TRX-", [&](const std::string& id)
	{
		return transactions.public_id_to_transaction.find(id) != transactions.public_id_to_transaction.end();
	});
}
}
