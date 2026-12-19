"""Backs: TWE gate 3. Order-independent digest of an events.bin (16-byte header 'CRUEV001' + uint64 n, then n 120-byte records, then
any tail): each record hashed to 64 bits (15 uint64 words x fixed odd multipliers, xor-shift mixed), hashes sorted, md5 of the sorted
array; the tail's md5 is printed apart. Equal digest = same multiset of records. usage: evset.py <events.bin>"""
import hashlib, sys, numpy as np
raw = np.memmap(sys.argv[1], np.uint8, "r"); assert bytes(raw[:8]) == b"CRUEV001", "bad magic"
n = int(np.frombuffer(bytes(raw[8:16]), np.uint64)[0]); end = 16 + n * 120
w = np.asarray(raw[16:end]).view(np.uint64).reshape(n, 15)
m = (np.arange(1, 16, dtype=np.uint64) * np.uint64(0x9E3779B97F4A7C15)) | np.uint64(1)
h = np.zeros(n, np.uint64)
with np.errstate(over="ignore"):
    for i in range(15):
        x = w[:, i] * m[i]; x ^= x >> np.uint64(29); h += x; h ^= h >> np.uint64(31); h *= np.uint64(0xBF58476D1CE4E5B9)
h.sort(); print(hashlib.md5(h.tobytes()).hexdigest()[:16], n, "tail", raw.size - end, hashlib.md5(bytes(raw[end:])).hexdigest()[:10])
