"""Backs: RUN_S.md Check lower edge (RS B). Per day: trk SIG lines, share with each *_ts key == 0, by exchange and by the
signal's name-like field; one sample line. stdin: '<day>\t<line>'."""
import re, sys, collections as C
KV = re.compile(r"(\w+)=('[^']*'|\S+)"); tot = C.Counter(); z = C.Counter(); keys = None; smp = {}
for ln in sys.stdin:
    d, s = ln.split("\t", 1); m = re.search(r"\btrk SIG (.*)$", s)
    if not m: continue
    kv = dict(KV.findall(m.group(1))); keys = keys or list(kv)
    sym = kv.get("symbol", kv.get("sym", kv.get("code", "?"))).strip("'"); dg = re.sub(r"\D", "", sym)[:6]
    ex = "SZ" if dg and int(dg) < 600000 else "SH" if dg else "?"
    nm = kv.get("name", kv.get("alpha", kv.get("src", kv.get("emitter", "-")))).strip("'")
    tot[(d, ex, nm)] += 1; smp.setdefault(d, s[:300])
    for k, v in kv.items():
        if k.endswith("ts") and v.strip("'") in ("0", "0.0"): z[(d, ex, nm, k)] += 1
print("SIG keys:", keys)
for d in sorted({k[0] for k in tot}):
    print(f"== {d} sample: {smp[d].strip()}")
    for (dd, ex, nm), n in sorted(tot.items()):
        if dd != d: continue
        zs = {k: v for (d2, e2, n2, k), v in z.items() if (d2, e2, n2) == (d, ex, nm)}
        print(f"  {ex} {nm[:30]:30s} n={n} zero_ts={zs}")
