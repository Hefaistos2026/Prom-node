# Promethium ($PROM)

A SHA-256 proof-of-work blockchain. Promethium is Bitcoin-derived, so it keeps
full Bitcoin Core functionality (wallets, transactions, RPC), with one addition:
an **optional per-miner difficulty discount** for miners who stake $PROM on
Solana.

## Overview

Anyone can mine Promethium with standard SHA-256 hardware (CPU, GPU, or ASIC).
Miners who stake $PROM on Solana can optionally claim an easier mining difficulty.
The discount is proven by a Solana (ed25519) signature embedded in the block's
coinbase and verified in consensus — no trusted middle-man at validation time,
and a normal (un-discounted) block needs no signature at all.

## Key features

- **SHA-256 proof of work** — standard, mergeable hardware
- **Staking discount (optional):** up to **5.0×** easier difficulty, scaled by
  how much $PROM you've staked on Solana (plus a referral bonus)
- **ed25519 signature verification** — the coinbase carries a Solana signature
  proving control of the staked address
- **Bitcoin-compatible** — full Bitcoin Core wallet/RPC/tooling
- **Native bech32 addresses** — `prom1q…`

## Network parameters

| Parameter | Value |
|-----------|-------|
| P2P port (mainnet) | 8144 |
| RPC port (mainnet) | 18105 |
| Address prefix (bech32) | `prom1` |
| Block time target | ~10 minutes (retargets every 2016 blocks) |
| Block reward | 50 PROM (halving every 210,000 blocks) |
| Max supply | 21,000,000 PROM |
| DNS seed | `seed.promethium.work` |

## Build & run

Requires a C++ toolchain, CMake, Boost, libevent, sqlite, plus `curl` and `jq`
at runtime.

```bash
cmake -B build -DBUILD_GUI=OFF -DENABLE_IPC=OFF
cmake --build build -j"$(nproc)" --target bitcoind bitcoin-cli
# binaries: build/bin/promd  build/bin/prom-cli
```

Minimal `~/.prom/bitcoin.conf`:

```
server=1
txindex=1
rpcuser=prom
rpcpassword=prom8004          # change this if you expose the RPC port
rpcbind=127.0.0.1
rpcallowip=127.0.0.1
rpcport=18105
addnode=seed.promethium.work:8144
fallbackfee=0.0001            # young chain has no fee-estimation data yet; needed to SEND
```

Run and verify:

```bash
./build/bin/promd -datadir="$HOME/.prom" -daemon
./build/bin/prom-cli -datadir="$HOME/.prom" getblockchaininfo
```

A full step-by-step (including agent-driven setup) is in
[`node-skill.md`](node-skill.md). More at **https://promethium.work**.

## Staking discount (optional)

If your mining address has staked $PROM on Solana, the node automatically mines
at a discounted difficulty — nothing to configure. The entitled multiplier is
verified by every node, so a miner cannot grant itself an unearned discount: a
block claiming a discount it isn't entitled to is rejected by the network.

## License

MIT. See [COPYING](COPYING).
