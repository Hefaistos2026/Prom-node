#ifndef BITCOIN_CHAINPARAMSSEEDS_H
#define BITCOIN_CHAINPARAMSSEEDS_H
/**
 * List of fixed seed nodes for the Promethium network
 * 
 * Promethium uses DNS seeds (seed.promethium.work) as primary discovery.
 * Fixed seeds cleared to prevent fallback to Bitcoin network.
 *
 * Each line contains a BIP155 serialized (networkID, addr, port) tuple.
 */

// Promethium mainnet: No fixed seeds - use DNS seeder only
// Note: Single null byte to satisfy C++ zero-length array restriction
// Seed loading code treats this as empty (size < minimum BIP155 entry)
static const uint8_t chainparams_seed_main[] = {0x00};

// Promethium testnet: No fixed seeds
static const uint8_t chainparams_seed_test[] = {0x00};

#endif // BITCOIN_CHAINPARAMSSEEDS_H
