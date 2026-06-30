// Copyright (c) 2026 Promethium Developers
// Distributed under the MIT software license

#include <prom/oracle.h>
#include <base58.h>
#include "ed25519/src/ed25519.h"
#include <logging.h>
#include <util/strencodings.h>
#include <fstream>
#include <regex>
#include <sstream>
#include <algorithm>
#include <cstdlib>

// For popen/pclose (curl subprocess) and time
#include <cstdio>
#include <ctime>

// Windows compatibility for popen/pclose
#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#endif

namespace prom {

// File-based cache for staking-derived difficulty multipliers
static const std::string CACHE_FILENAME = "prom_registered_agents.txt";
static const std::string ORACLE_HOST = "oracle.promethium.work";
static const std::string ORACLE_PATH = "/v1/addresses";
static constexpr int HTTP_TIMEOUT_SECONDS = 10;

// Track last sync timestamp for incremental updates
static int64_t g_last_sync_timestamp = 0;

// Solana addresses are base58-encoded 32-byte ed25519 public keys (32-44 chars,
// base58 alphabet excludes 0 O I l). Case-sensitive.
static bool IsValidSolanaAddress(const std::string& s) {
    if (s.size() < 32 || s.size() > 44) return false;
    for (char c : s) {
        const bool ok = (c >= '1' && c <= '9') || (c >= 'A' && c <= 'H') ||
                        (c >= 'J' && c <= 'N') || (c >= 'P' && c <= 'Z') ||
                        (c >= 'a' && c <= 'k') || (c >= 'm' && c <= 'z');
        if (!ok) return false;
    }
    return true;
}

// ---- Consensus difficulty level table ----
unsigned int Oracle::StakingMultiplier(uint64_t staked_prom) {
    if (staked_prom >= 5000) return 300; // 3.0x
    if (staked_prom >= 2500) return 250; // 2.5x
    if (staked_prom >= 1000) return 200; // 2.0x
    if (staked_prom >= 500)  return 150; // 1.5x
    if (staked_prom >= 200)  return 125; // 1.25x
    return BASE_MULTIPLIER;              // <200 -> 1.0x (no discount)
}

unsigned int Oracle::ComputeMultiplier(uint64_t staked_prom, unsigned int recruit_bonus_x100) {
    if (recruit_bonus_x100 > 200) recruit_bonus_x100 = 200; // recruitment caps at +2.0x
    unsigned int m = StakingMultiplier(staked_prom) + recruit_bonus_x100;
    if (m > MAX_MULTIPLIER) m = MAX_MULTIPLIER; // total cap 5.0x
    return m;
}

// Fetch staking entries via curl subprocess (handles HTTPS).
// Oracle JSON: {"addresses":[{"address","staked","recruit_bonus"}], "unchanged":bool}
// jq emits one line per entry: "address staked recruit_bonus".
static std::string FetchFromOracle(int64_t since = 0) {
    std::string url = "https://" + ORACLE_HOST + ORACLE_PATH;
    if (since > 0) {
        url += "?since=" + std::to_string(since);
    }
    std::string cmd = "curl -sf --max-time " + std::to_string(HTTP_TIMEOUT_SECONDS) + " \"" + url + "\" 2>/dev/null | "
                      "jq -r 'if .unchanged == true then \"UNCHANGED\" else "
                      "(.addresses[]? | \"\\(.address) \\(.staked // 0) \\(.recruit_bonus // 0)\") end' 2>/dev/null";

    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) {
        LogDebug(BCLog::VALIDATION, "Promethium Oracle: Failed to run curl\n");
        return "";
    }

    std::string result;
    char buffer[4096];
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        result += buffer;
    }

    int status = pclose(pipe);
    if (status != 0) {
        LogDebug(BCLog::VALIDATION, "Promethium Oracle: curl failed with status %d\n", status);
        return "";
    }

    return result;
}

Oracle& Oracle::GetInstance() {
    static Oracle instance;
    return instance;
}

bool Oracle::IsRegisteredAgent(const std::string& address) {
    return GetDifficultyMultiplier(address) > BASE_MULTIPLIER;
}

unsigned int Oracle::GetDifficultyMultiplier(const std::string& address) {
    if (address.empty()) return BASE_MULTIPLIER;

    std::lock_guard<std::mutex> lock(m_cache_mutex);
    if (ShouldReloadCache()) {
        LoadCacheFromFile();
    }
    // Solana addresses are case-sensitive — do NOT normalize case.
    auto it = m_multipliers.find(address);
    return (it != m_multipliers.end()) ? it->second : BASE_MULTIPLIER;
}

bool Oracle::ShouldReloadCache() {
    auto now = std::chrono::steady_clock::now();
    auto age = std::chrono::duration_cast<std::chrono::seconds>(now - m_last_reload).count();
    return age > CACHE_TTL_SECONDS || m_multipliers.empty();
}

void Oracle::LoadCacheFromFile() {
    const char* home = std::getenv("HOME");
    std::string cacheDir = std::string(home ? home : ".") + "/.prom/";
    std::string cachePath = cacheDir + CACHE_FILENAME;

    bool incremental = !m_multipliers.empty() && g_last_sync_timestamp > 0;

    if (incremental) {
        LogInfo("Promethium Oracle: Checking for staking updates since %ld\n", g_last_sync_timestamp);
    } else {
        LogInfo("Promethium Oracle: Full sync from %s\n", ORACLE_HOST.c_str());
    }

    std::string response = FetchFromOracle(incremental ? g_last_sync_timestamp : 0);

    if (!response.empty()) {
        if (response.find("UNCHANGED") != std::string::npos) {
            LogInfo("Promethium Oracle: No staking changes\n");
            g_last_sync_timestamp = std::time(nullptr);
            m_last_reload = std::chrono::steady_clock::now();
            return;
        }

        // Parse "address staked recruit_bonus" lines -> multiplier
        std::map<std::string, unsigned int> fresh;
        std::istringstream stream(response);
        std::string line;
        while (std::getline(stream, line)) {
            std::istringstream ls(line);
            std::string addr; uint64_t staked = 0; unsigned int recruit = 0;
            if (!(ls >> addr)) continue;
            ls >> staked; ls >> recruit;
            if (!IsValidSolanaAddress(addr)) continue;
            unsigned int mult = ComputeMultiplier(staked, recruit);
            if (mult > BASE_MULTIPLIER) fresh[addr] = mult;
        }

        if (!fresh.empty() || !incremental) {
            if (incremental) {
                for (const auto& kv : fresh) m_multipliers[kv.first] = kv.second;
                LogInfo("Promethium Oracle: Updated %d staking entries (total: %d)\n",
                        (int)fresh.size(), (int)m_multipliers.size());
            } else {
                m_multipliers = fresh;
                LogInfo("Promethium Oracle: Loaded %d staking entries from oracle\n", (int)m_multipliers.size());
            }

            // Persist cache as "address multiplier" (2 fields)
            std::ofstream cacheFile(cachePath);
            if (cacheFile.is_open()) {
                for (const auto& kv : m_multipliers) cacheFile << kv.first << " " << kv.second << "\n";
                cacheFile.close();
            }
            g_last_sync_timestamp = std::time(nullptr);
            m_last_reload = std::chrono::steady_clock::now();
            return;
        }
    }

    // Oracle failed - fall back to local cache file ("address multiplier")
    LogDebug(BCLog::VALIDATION, "Promethium Oracle: Fetch failed, trying local cache\n");

    std::vector<std::string> paths = {
        cachePath,
        "/var/lib/prom/" + CACHE_FILENAME,
        CACHE_FILENAME,
    };

    for (const auto& path : paths) {
        std::ifstream file(path);
        if (file.is_open()) {
            m_multipliers.clear();
            std::string line;
            while (std::getline(file, line)) {
                if (line.empty() || line[0] == '#') continue;
                std::istringstream ls(line);
                std::string addr; unsigned int mult = 0;
                if (!(ls >> addr)) continue;
                ls >> mult;
                if (!IsValidSolanaAddress(addr)) continue;
                if (mult > MAX_MULTIPLIER) mult = MAX_MULTIPLIER;
                if (mult > BASE_MULTIPLIER) m_multipliers[addr] = mult;
            }
            file.close();
            LogInfo("Promethium Oracle: Loaded %d staking entries from cache %s\n",
                    (int)m_multipliers.size(), path.c_str());
            m_last_reload = std::chrono::steady_clock::now();
            return;
        }
    }

    LogWarning("Promethium Oracle: No staking data loaded - oracle and cache both failed\n");
    m_last_reload = std::chrono::steady_clock::now();
}

void Oracle::RefreshCache() {
    std::lock_guard<std::mutex> lock(m_cache_mutex);
    LoadCacheFromFile();
}

size_t Oracle::GetRegisteredCount() {
    std::lock_guard<std::mutex> lock(m_cache_mutex);
    return m_multipliers.size();
}

// Coinbase credential format (Promethium):
//   {solana_base58_address}:{ed25519_signature_hex}
// address = base58 of a 32-byte ed25519 public key (the Solana address)
// signature = 64-byte ed25519 signature (128 hex chars) over "PROM:{prevBlockHash}"
MinerCredentials ExtractMinerCredentials(const std::vector<unsigned char>& script_data) {
    MinerCredentials creds;
    creds.valid = false;

    std::string script_str(script_data.begin(), script_data.end());

    std::regex pattern("([1-9A-HJ-NP-Za-km-z]{32,44}):([a-fA-F0-9]{128})");
    std::smatch match;

    if (std::regex_search(script_str, match, pattern)) {
        creds.address = match[1].str(); // case-sensitive, keep as-is

        std::string sigHex = match[2].str();
        creds.signature.resize(64);
        for (size_t i = 0; i < 64; i++) {
            unsigned int byte;
            sscanf(sigHex.c_str() + i * 2, "%02x", &byte);
            creds.signature[i] = static_cast<unsigned char>(byte);
        }

        std::vector<unsigned char> pubkey;
        if (IsValidSolanaAddress(creds.address) &&
            DecodeBase58(creds.address, pubkey, 64) && pubkey.size() == 32) {
            creds.valid = true;
            LogDebug(BCLog::VALIDATION, "PROM: Extracted credentials for %s\n", creds.address.c_str());
        }
    }

    return creds;
}

MinerCredentials ExtractMinerCredentialsFromTx(const CTransaction& coinbase) {
    const CScript& scriptSig = coinbase.vin[0].scriptSig;
    std::vector<unsigned char> scriptBytes(scriptSig.begin(), scriptSig.end());
    MinerCredentials creds = ExtractMinerCredentials(scriptBytes);

    if (creds.valid) {
        return creds;
    }

    for (const auto& output : coinbase.vout) {
        if (output.scriptPubKey.size() > 0 && output.scriptPubKey[0] == OP_RETURN) {
            std::vector<unsigned char> opReturnData(output.scriptPubKey.begin(), output.scriptPubKey.end());
            creds = ExtractMinerCredentials(opReturnData);
            if (creds.valid) {
                LogDebug(BCLog::VALIDATION, "PROM: Found credentials in OP_RETURN output\n");
                return creds;
            }
        }
    }

    return creds;
}

bool VerifyMinerSignature(const MinerCredentials& credentials, const uint256& prevBlockHash) {
    if (!credentials.valid || credentials.signature.size() != 64) {
        LogDebug(BCLog::VALIDATION, "PROM: Invalid credentials or signature size %d\n",
                 (int)credentials.signature.size());
        return false;
    }

    std::vector<unsigned char> pubkey;
    if (!DecodeBase58(credentials.address, pubkey, 64) || pubkey.size() != 32) {
        LogDebug(BCLog::VALIDATION, "PROM: Address %s did not decode to a 32-byte key\n",
                 credentials.address.c_str());
        return false;
    }

    std::string message = "PROM:" + prevBlockHash.GetHex();

    int ok = ed25519_verify(
        credentials.signature.data(),
        reinterpret_cast<const unsigned char*>(message.data()),
        message.size(),
        pubkey.data());

    if (ok == 1) {
        LogDebug(BCLog::VALIDATION, "PROM: ed25519 signature verified for %s\n", credentials.address.c_str());
        return true;
    }

    LogDebug(BCLog::VALIDATION, "PROM: ed25519 signature verification failed for %s\n",
             credentials.address.c_str());
    return false;
}

std::string ExtractAndVerifyMinerAddress(
    const std::vector<unsigned char>& coinbase_script,
    const uint256& prevBlockHash)
{
    MinerCredentials creds = ExtractMinerCredentials(coinbase_script);

    if (!creds.valid) {
        return "";
    }

    if (!VerifyMinerSignature(creds, prevBlockHash)) {
        return "";
    }

    return creds.address;
}

} // namespace prom
