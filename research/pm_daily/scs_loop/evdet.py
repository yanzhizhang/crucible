"""Backs: TWE gate. Two events.bin of the same day (120-byte records): md5, differing record count, and whether the differing
records are a permutation of each other (same multiset) -- i.e. only the order of tied events moved. usage: evdet.py <a> <b>"""
import hashlib, sys, numpy as np
R = 120
a = np.fromfile(sys.argv[1], np.uint8); b = np.fromfile(sys.argv[2], np.uint8)
print("md5", hashlib.md5(a).hexdigest()[:12], hashlib.md5(b).hexdigest()[:12], "sizes", a.size, b.size)
if a.size != b.size or a.size % R: sys.exit("size differs / not 120-byte records")
A = a.reshape(-1, R); B = b.reshape(-1, R); d = np.flatnonzero((A != B).any(1))
print("records", A.shape[0], "differing", d.size)
if d.size:
    va = np.sort(np.ascontiguousarray(A[d]).view(f"V{R}").ravel()); vb = np.sort(np.ascontiguousarray(B[d]).view(f"V{R}").ravel())
    print("differing rows are a permutation of each other:", bool((va == vb).all()))
    sid = A[d, :4].copy().view("<i4").ravel(); print("sids touched", np.unique(sid).size, "first idx", d[:5].tolist(), "spans", int(d.max() - d.min()) + 1)
    col = (A[d] != B[d]).any(0); print("byte columns that differ:", np.flatnonzero(col).tolist()[:40])
