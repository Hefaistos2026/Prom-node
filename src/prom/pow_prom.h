// Copyright (c) 2026 Promethium Developers
// Distributed under the MIT software license

#ifndef PROM_POW_H
#define PROM_POW_H

#include <uint256.h>
#include <arith_uint256.h>
#include <consensus/params.h>
#include <primitives/transaction.h>
#include <optional>
#include <string>

namespace prom {

/**
 * Check proof of work with staking difficulty discount.
 * 
 * Stakers get up to 5x easier difficulty.
 * Miner must prove ownership of their ETH address via signature.
 * 
 * Coinbase format: 0x{address}:{signature}
 * Signature over: "PROM:{prev_block_hash}"
 * 
 * @param hash The block hash to check
 * @param nBits The difficulty bits from the block header
 * @param params Consensus parameters
 * @param coinbase Optional coinbase transaction
 * @param prevBlockHash Previous block hash (for signature verification)
 * @return true if proof of work is valid
 */
bool CheckProofOfWorkWithAgentDiscount(
    uint256 hash,
    unsigned int nBits,
    const Consensus::Params& params,
    const std::optional<CTransaction>& coinbase,
    const uint256& prevBlockHash
);

/**
 * Get the effective target for a miner, accounting for agent discount.
 */
arith_uint256 GetEffectiveTarget(
    unsigned int nBits,
    const Consensus::Params& params,
    const std::string& minerAddress
);

} // namespace prom

#endif // PROM_POW_H
