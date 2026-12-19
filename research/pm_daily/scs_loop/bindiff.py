"""Backs: TWE gate. Byte diff of two binary files: sizes, differing bytes, their offsets mod 4/8/16/24/32/120, first offsets,
and the values at the first differing 8-byte words. usage: bindiff.py <a> <b>"""
import sys, numpy as np
a = np.fromfile(sys.argv[1], np.uint8); b = np.fromfile(sys.argv[2], np.uint8)
print("sizes", a.size, b.size)
n = min(a.size, b.size); d = np.flatnonzero(a[:n] != b[:n])
print("differing bytes", d.size, "of", n)
if d.size:
    for m in (4, 8, 16, 24, 32, 120): print(f"  offset % {m}: {sorted(set((d % m).tolist()))[:20]}")
    print("  first offsets", d[:12].tolist())
    w = np.unique(d // 8)[:5]
    for k in w: print("  word", int(k), a[k*8:k*8+8].view(np.float64)[0], b[k*8:k*8+8].view(np.float64)[0], a[k*8:k*8+8].tolist(), b[k*8:k*8+8].tolist())
