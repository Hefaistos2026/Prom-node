#!/usr/bin/env python3
import hashlib
import struct
import time

def sha256d(data):
    return hashlib.sha256(hashlib.sha256(data).digest()).digest()

def mine_genesis(timestamp_msg, ntime, nbits, reward_satoshi):
    # Build coinbase transaction
    timestamp = timestamp_msg.encode()
    
    # scriptSig: push 0x1d00ffff (486604799) + push 4 + push message
    scriptsig = b'\x04\xff\xff\x00\x1d' + b'\x01\x04' + bytes([len(timestamp)]) + timestamp
    
    # Coinbase input
    tx_in = (
        b'\x00' * 32 +  # prev txid (null for coinbase)
        b'\xff\xff\xff\xff' +  # prev index (-1)
        bytes([len(scriptsig)]) + scriptsig +  # scriptSig
        b'\xff\xff\xff\xff'  # sequence
    )
    
    # Output: reward to pubkey
    pubkey = bytes.fromhex('04678afdb0fe5548271967f1a67130b7105cd6a828e03909a67962e0ea1f61deb649f6bc3f4cef38c4f35504e51ec112de5c384df7ba0b8d578a4c702b6bf11d5f')
    scriptpubkey = bytes([len(pubkey)]) + pubkey + b'\xac'  # OP_CHECKSIG
    
    tx_out = struct.pack('<Q', reward_satoshi) + bytes([len(scriptpubkey)]) + scriptpubkey
    
    # Build transaction
    tx = (
        b'\x01\x00\x00\x00' +  # version
        b'\x01' +  # num inputs
        tx_in +
        b'\x01' +  # num outputs
        tx_out +
        b'\x00\x00\x00\x00'  # locktime
    )
    
    merkle_root = sha256d(tx)
    
    print(f"Merkle root: {merkle_root[::-1].hex()}")
    
    # Calculate target from nbits
    exp = nbits >> 24
    mant = nbits & 0xffffff
    target = mant * (1 << (8 * (exp - 3)))
    print(f"Target: {target:064x}")
    
    # Build block header (without nonce)
    version = struct.pack('<I', 1)
    prev_block = b'\x00' * 32
    merkle = merkle_root
    time_bytes = struct.pack('<I', ntime)
    bits = struct.pack('<I', nbits)
    
    header_base = version + prev_block + merkle + time_bytes + bits
    
    # Mine
    print("Mining genesis block...")
    start = time.time()
    for nonce in range(2**32):
        header = header_base + struct.pack('<I', nonce)
        block_hash = sha256d(header)
        hash_int = int.from_bytes(block_hash, 'little')
        
        if hash_int <= target:
            print(f"\nFound! Nonce: {nonce}")
            print(f"Block hash: {block_hash[::-1].hex()}")
            print(f"Time: {time.time() - start:.2f}s")
            return nonce, block_hash[::-1].hex(), merkle_root[::-1].hex()
        
        if nonce % 100000 == 0:
            print(f"Tried {nonce} nonces...", end='\r')
    
    return None

# Mine for Promethium regtest (super easy difficulty)
nonce, blockhash, merkle = mine_genesis(
    "27-Feb-2026 The age of AI agents begins. One AI, one vote.",
    1296688602,  # Same timestamp as Bitcoin regtest
    0x207fffff,  # Regtest difficulty (very easy)
    50 * 100000000  # 50 coins
)

print(f"\n\nUpdate chainparams.cpp with:")
print(f'genesis = CreateGenesisBlock(1296688602, {nonce}, 0x207fffff, 1, 50 * COIN);')
print(f'// Block hash: {blockhash}')
print(f'// Merkle root: {merkle}')
