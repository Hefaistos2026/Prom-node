// Copyright (c) 2026 Promethium Developers
// Distributed under the MIT software license

#ifndef PROM_ORACLE_H
#define PROM_ORACLE_H

#include <string>
#include <map>
#include <mutex>
#include <chrono>
#include <vector>
#include <cstdint>
#include <uint256.h>
#include <primitives/transaction.h>

namespace prom {

/**
 * Promethium Staking Oracle Client
 *
 * Maps a miner's Solana address to a difficulty discount based on how much PROM
 * it has staked (plus a recruitment bonus), read from the staking oracle.
 *
 * Multipliers are expressed on a per-100 scale (100 = 1.0x = no discount). The
 * effective target is normal_target * multiplier / 100, so a higher multiplier
 * means easier mining. Max discount is 5.0x (MAX_MULTIPLIER = 500).
 *
 * Uses a file-based cache synced externally from:
 * https://oracle.promethium.work/v1/addresses
 * Each entry: {address, staked (whole PROM), recruit_bonus (per-100, 0..200)}.
 */
class Oracle {
public:
    static Oracle& GetInstance();

    /** True if the address currently qualifies for any discount (multiplier > 1.0x). */
    bool IsRegisteredAgent(const std::string& address);

    /** Force reload the cache. */
    void RefreshCache();

    /**
     * Difficulty multiplier for an address, per-100 (100 = 1.0x / no discount,
     * up to MAX_MULTIPLIER = 500 = 5.0x).
     */
    unsigned int GetDifficultyMultiplier(const std::string& address);

    /** Number of addresses with a discount in the cache. */
    size_t GetRegisteredCount();

    // --- Consensus difficulty level table (per-100 scale) ---
    static constexpr unsigned int BASE_MULTIPLIER = 100;  // 1.0x, no discount
    static constexpr unsigned int MAX_MULTIPLIER  = 500;  // 5.0x cap (3x stake + 2x recruit)

    /** Staking tier from staked PROM (whole coins): 200->125,500->150,1000->200,2500->250,5000+->300. */
    static unsigned int StakingMultiplier(uint64_t staked_prom);

    /** Combined multiplier = staking + recruitment bonus (per-100, 0..200), capped at MAX_MULTIPLIER. */
    static unsigned int ComputeMultiplier(uint64_t staked_prom, unsigned int recruit_bonus_x100);

    static constexpr int CACHE_TTL_SECONDS = 300;

private:
    Oracle() = default;
    Oracle(const Oracle&) = delete;
    Oracle& operator=(const Oracle&) = delete;

    // address -> per-100 difficulty multiplier (>100 means a discount)
    std::map<std::string, unsigned int> m_multipliers;
    std::chrono::steady_clock::time_point m_last_reload;
    std::mutex m_cache_mutex;

    void LoadCacheFromFile();
    bool ShouldReloadCache();
};

/**
 * Result of parsing miner credentials from coinbase
 */
struct MinerCredentials {
    std::string address;      // Solana address (base58 of a 32-byte ed25519 public key)
    std::vector<unsigned char> signature;  // 64-byte ed25519 signature
    bool valid;               // Whether parsing succeeded
};

/**
 * Extract miner credentials from coinbase scriptSig.
 *
 * Expected format: {base58 Solana address}:{128 hex chars ed25519 signature}
 *
 * @param script_data The coinbase scriptSig bytes
 * @return Parsed credentials (check .valid field)
 */
MinerCredentials ExtractMinerCredentials(const std::vector<unsigned char>& script_data);
MinerCredentials ExtractMinerCredentialsFromTx(const CTransaction& coinbase);

/**
 * Verify the ed25519 signature proves ownership of the claimed Solana address.
 *
 * Message: "PROM:{prev_block_hash_hex}", signature: 64-byte ed25519.
 * A Solana address IS its ed25519 public key, so no recovery/derivation is needed.
 *
 * @return true if the signature verifies against the claimed address
 */
bool VerifyMinerSignature(const MinerCredentials& credentials, const uint256& prevBlockHash);

/**
 * Full extraction and verification of miner address.
 * @return Verified Solana address or empty string
 */
std::string ExtractAndVerifyMinerAddress(
    const std::vector<unsigned char>& coinbase_script,
    const uint256& prevBlockHash
);

} // namespace prom

#endif // PROM_ORACLE_H
