// Copyright (c) 2026 Promethium Developers
// Distributed under the MIT software license

#include <prom/pow_prom.h>
#include <prom/oracle.h>
#include <arith_uint256.h>
#include <logging.h>
#include <pow.h>
#include <script/script.h>

namespace prom {

arith_uint256 GetEffectiveTarget(
    unsigned int nBits,
    const Consensus::Params& params,
    const std::string& minerAddress)
{
    auto bnTarget = DeriveTarget(nBits, params.powLimit);
    if (!bnTarget) {
        return arith_uint256(0);
    }
    
    arith_uint256 target = *bnTarget;
    
    if (!minerAddress.empty()) {
        unsigned int multiplier = Oracle::GetInstance().GetDifficultyMultiplier(minerAddress);
        if (multiplier > Oracle::BASE_MULTIPLIER) {
            // effective target = target * multiplier / 100 (per-100 scale, up to 5.0x)
            // Do NOT cap at powLimit - the discount intentionally exceeds it
            arith_uint256 maxTarget = ~arith_uint256(0);
            if (target > maxTarget / arith_uint256(multiplier)) {
                target = maxTarget; // discount exceeds hash space; any hash passes
            } else {
                target *= multiplier;
                target /= arith_uint256(Oracle::BASE_MULTIPLIER);
            }
            
            LogDebug(BCLog::VALIDATION, "PROM: Staking discount %u/100 applied for %s\n", multiplier, minerAddress.c_str());
        }
    }
    
    return target;
}

bool CheckProofOfWorkWithAgentDiscount(
    uint256 hash,
    unsigned int nBits,
    const Consensus::Params& params,
    const std::optional<CTransaction>& coinbase,
    const uint256& prevBlockHash)
{
    auto bnTarget = DeriveTarget(nBits, params.powLimit);
    if (!bnTarget) {
        return false;
    }
    
    arith_uint256 hashValue = UintToArith256(hash);
    
    // Check if it passes normal difficulty
    if (hashValue <= *bnTarget) {
        return true;
    }
    
    // Try agent discount
    if (!coinbase.has_value() || coinbase->vin.empty()) {
        LogDebug(BCLog::VALIDATION, "PROM: No coinbase for agent check\n");
        return false;
    }
    
    // Extract miner credentials from coinbase (checks scriptSig and OP_RETURN)
    MinerCredentials creds = ExtractMinerCredentialsFromTx(*coinbase);
    
    if (!creds.valid) {
        LogDebug(BCLog::VALIDATION, "PROM: No valid address format in coinbase\n");
        return false;
    }
    
    std::string minerAddress = creds.address;
    LogDebug(BCLog::VALIDATION, "PROM: Found miner address %s in coinbase\n", minerAddress);
    
    // Check if miner is a registered agent
    if (!Oracle::GetInstance().IsRegisteredAgent(minerAddress)) {
        LogDebug(BCLog::VALIDATION, "PROM: Miner %s is not a registered agent\n", minerAddress);
        return false;
    }
    
    // SECURITY: Verify signature proves ownership of the registered address
    // Miner must sign "PROM:{prev_block_hash}" with their Solana key
    if (!VerifyMinerSignature(creds, prevBlockHash)) {
        LogDebug(BCLog::VALIDATION, "PROM: Signature verification failed for %s\n", minerAddress);
        return false;
    }
    
    LogDebug(BCLog::VALIDATION, "PROM: Signature verified for %s\n", minerAddress);
    
    // Get effective target with discount
    arith_uint256 effectiveTarget = GetEffectiveTarget(nBits, params, minerAddress);
    
    if (effectiveTarget == 0) {
        return false;
    }
    
    // Check against effective target
    if (hashValue > effectiveTarget) {
        LogDebug(BCLog::VALIDATION, "PROM: Hash still too high even with discount\n");
        return false;
    }
    
    LogInfo("PROM: Block accepted with agent discount for %s\n", minerAddress);
    return true;
}

} // namespace prom
