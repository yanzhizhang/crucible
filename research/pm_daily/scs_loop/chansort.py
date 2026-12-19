"""Backs: TWE gate. chan.bin content independent of record order: 16-byte header + (sid i4, pad i4, high f8, low f8) records,
sorted by sid, md5 per file; also header md5. usage: chansort.py <chan.bin>..."""
import hashlib, sys, numpy as np
dt = np.dtype([("sid", "<i4"), ("pad", "<i4"), ("high", "<f8"), ("low", "<f8")])
for p in sys.argv[1:]:
    raw = open(p, "rb").read(); h = (len(raw) - 16) % dt.itemsize == 0
    head, body = (raw[:16], raw[16:]) if h else (b"", raw)
    r = np.frombuffer(body, dt).copy(); r["pad"] = 0; r.sort(order="sid")
    print(f"{p}: n {r.size} header {hashlib.md5(head).hexdigest()[:10]} sorted {hashlib.md5(r.tobytes()).hexdigest()[:16]} pad-nonzero {int((np.frombuffer(body, dt)['pad'] != 0).sum())}")
