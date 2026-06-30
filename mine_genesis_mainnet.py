#!/usr/bin/env python3
"""
Promethium Mainnet Genesis Block Miner

This will take hours to days on CPU. Consider GPU mining for faster results.
Progress is saved periodically so you can resume if interrupted.
"""

import hashlib
import struct
import time
import os
import json

def sha256d(data):
    return hashlib.sha256(hashlib.sha256(data).digest()).digest()

def mine_genesis(timestamp_msg, ntime, nbits, reward_satoshi, start_nonce=0, progress_file='genesis_progress.json'):
    # Build coinbase transaction
    timestamp = timestamp_msg.encode()
    
    # scriptSig: push nbits + push 4 + push message
    scriptsig = b'\x04\xff\xff\x00\x1d' + b'\x01\x04' + bytes([len(timestamp)]) + timestamp
    
    # Coinbase input
    tx_in = (
        b'\x00' * 32 +  # prev txid (null for coinbase)
        b'\xff\xff\xff\xff' +  # prev index (-1)
        bytes([len(scriptsig)]) + scriptsig +
        b'\xff\xff\xff\xff'  # sequence
    )
    
    # Output: reward to pubkey (same as Bitcoin genesis)
    pubkey = bytes.fromhex('04678afdb0fe5548271967f1a67130b7105cd6a828e03909a67962e0ea1f61deb649f6bc3f4cef38c4f35504e51ec112de5c384df7ba0b8d578a4c702b6bf11d5f')
    scriptpubkey = bytes([len(pubkey)]) + pubkey + b'\xac'
    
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
    
    print(f"Genesis Message: {timestamp_msg}")
    print(f"Timestamp: {ntime} ({time.ctime(ntime)})")
    print(f"nBits: 0x{nbits:08x}")
    print(f"Merkle root: {merkle_root[::-1].hex()}")
    
    # Calculate target from nbits
    exp = nbits >> 24
    mant = nbits & 0xffffff
    target = mant * (1 << (8 * (exp - 3)))
    print(f"Target: {target:064x}")
    print(f"Difficulty: ~{(0xffff * 2**208) / target:.2f}")
    
    # Build block header (without nonce)
    version = struct.pack('<I', 1)
    prev_block = b'\x00' * 32
    merkle = merkle_root
    time_bytes = struct.pack('<I', ntime)
    bits = struct.pack('<I', nbits)
    
    header_base = version + prev_block + merkle + time_bytes + bits
    
    # Mining loop
    print(f"\nMining from nonce {start_nonce}...")
    print("Press Ctrl+C to pause and save progress\n")
    
    start = time.time()
    nonce = start_nonce
    last_save = time.time()
    hash_count = 0
    
    try:
        while nonce < 2**32:
            header = header_base + struct.pack('<I', nonce)
            block_hash = sha256d(header)
            hash_int = int.from_bytes(block_hash, 'little')
            hash_count += 1
            
            if hash_int <= target:
                print(f"\n{'='*60}")
                print(f"FOUND GENESIS BLOCK!")
                print(f"{'='*60}")
                print(f"Nonce: {nonce}")
                print(f"Block hash: {block_hash[::-1].hex()}")
                print(f"Merkle root: {merkle_root[::-1].hex()}")
                print(f"Time to find: {time.time() - start:.2f}s")
                print(f"Total hashes: {hash_count:,}")
                
                # Save result
                result = {
                    'found': True,
                    'nonce': nonce,
                    'hash': block_hash[::-1].hex(),
                    'merkle': merkle_root[::-1].hex(),
                    'message': timestamp_msg,
                    'ntime': ntime,
                    'nbits': nbits
                }
                with open('genesis_result.json', 'w') as f:
                    json.dump(result, f, indent=2)
                
                print(f"\n\nUpdate chainparams.cpp with:")
                print(f'genesis = CreateGenesisBlock({ntime}, {nonce}, 0x{nbits:08x}, 1, 50 * COIN);')
                print(f'assert(consensus.hashGenesisBlock == uint256S("0x{block_hash[::-1].hex()}"));')
                print(f'assert(genesis.hashMerkleRoot == uint256S("0x{merkle_root[::-1].hex()}"));')
                
                return nonce, block_hash[::-1].hex(), merkle_root[::-1].hex()
            
            # Progress update every 10 seconds
            if time.time() - last_save > 10:
                elapsed = time.time() - start
                hashrate = hash_count / elapsed
                print(f"Nonce: {nonce:,} | Hash rate: {hashrate:,.0f} H/s | Elapsed: {elapsed/60:.1f} min", end='\r')
                
                # Save progress every minute
                if time.time() - last_save > 60:
                    with open(progress_file, 'w') as f:
                        json.dump({'nonce': nonce, 'hash_count': hash_count}, f)
                    last_save = time.time()
            
            nonce += 1
            
    except KeyboardInterrupt:
        print(f"\n\nPaused at nonce {nonce}")
        print(f"Total hashes: {hash_count:,}")
        print(f"Elapsed: {(time.time() - start)/60:.1f} minutes")
        
        with open(progress_file, 'w') as f:
            json.dump({'nonce': nonce, 'hash_count': hash_count}, f)
        print(f"Progress saved to {progress_file}")
        print(f"Resume with: python3 {__file__} --resume")
        
    return None

if __name__ == '__main__':
    import sys
    
    # Check for resume
    start_nonce = 0
    progress_file = 'genesis_progress.json'
    
    if '--resume' in sys.argv and os.path.exists(progress_file):
        with open(progress_file) as f:
            progress = json.load(f)
            start_nonce = progress['nonce']
            print(f"Resuming from nonce {start_nonce:,}")
    
    # Promethium Mainnet Genesis
    # Using Bitcoin's original difficulty for legitimacy
    result = mine_genesis(
        timestamp_msg="28-Feb-2026 The age of AI agents begins. One AI, one vote.",
        ntime=1740736800,  # Feb 28, 2026 09:00 UTC
        nbits=0x1d00ffff,  # Bitcoin mainnet difficulty
        reward_satoshi=50 * 100000000,  # 50 Promethium
        start_nonce=start_nonce,
        progress_file=progress_file
    )
