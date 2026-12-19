"""Backs: SZ offset clock check (no run). ZZUP pf.t / ps.t at the end of D in PM's pmhost replay (dump_end.jz), in 224 (sod of
the next day) and in our engine (engine_<D>.json.gz), per exchange; plus, per stock, the trading clock of its last snapshot
by local stamp (t), by exchange time (tc(s)) and by whole-second exchange time, from the lake events.bin, to see which clock
each .t equals. usage: tcheck.py <pm dump_end.jz> <224 sod next .jz> <engine json.gz> <events.bin> <stop s>"""
import gzip, json, sys, numpy as np
def ld(p):
    with gzip.open(p) as f: d = json.load(f)
    return d["stocks"] if isinstance(d, dict) and isinstance(d.get("stocks"), dict) else d
def zt(d):
    o = {}
    for s, v in d.items():
        if not str(s).isdigit(): continue
        def walk(x, pre=""):
            if isinstance(x, dict):
                for k, y in x.items(): yield from walk(y, f"{pre}.{k}" if pre else k)
            elif isinstance(x, (int, float)) and not isinstance(x, bool): yield pre, float(x)
        kv = {k: x for k, x in walk(v) if "zzup" in k.lower() and k.endswith((".t"))}
        if kv: o[int(s)] = kv
    return o
P, T, E = zt(ld(sys.argv[1])), zt(ld(sys.argv[2])), zt(ld(sys.argv[3]))
DT = np.dtype([("sid", "<i4"), ("mkt", "<i2"), ("kind", "<i2"), ("t", "<f8"), ("s", "<f8"), ("lsod", "<f8"), ("price", "<f8"), ("f", "<f8", (10,))])
raw = np.memmap(sys.argv[4], np.uint8, "r"); n = int(np.frombuffer(bytes(raw[8:16]), np.uint64)[0]); a = np.frombuffer(raw[16:16 + n * 120], DT)
a = a[a["kind"] == 0]
tc = lambda s: np.where(s < 41400, s - 34200, np.where(s < 46800, 7200, s - 46800 + 7200))
last = {}
for sid in np.unique(a["sid"]):
    x = a[a["sid"] == sid]; i = np.argmax(x["t"])
    last[int(sid)] = (x["t"][i], float(tc(x["s"][i])), float(tc(np.floor(x["s"][i]))), x["s"][i], int((x["s"] >= 53820).sum()), x["lsod"][i])
keys = sorted({k for d in T.values() for k in d})
print("keys", keys)
for ex, f in (("SZ", lambda s: s < 600000), ("SH", lambda s: s >= 600000)):
    ss = [s for s in T if f(s) and s in P and s in E]
    for k in keys:
        dp = np.array([P[s].get(k, np.nan) - T[s][k] for s in ss]); de = np.array([E[s].get(k, np.nan) - T[s][k] for s in ss])
        u, c = np.unique(np.round(dp, 3), return_counts=True); top = sorted(zip(c, u), reverse=True)[:5]
        print(f"{ex} {k} n {len(ss)}: PM-224 exact {np.mean(np.abs(dp) < 1e-6):.3f} top diffs {[(float(v), int(m)) for m, v in top]}; engine-224 exact {np.mean(np.abs(de) < 1e-6):.3f}")
    for s in ss[:4]:
        L = last.get(s)
        print(f"  {s}: " + " ".join(f"{k} pm {P[s].get(k)} 224 {T[s][k]} eng {E[s].get(k)}" for k in keys)
              + (f" | last snap t(local) {L[0]:.3f} tc(exch) {L[1]:.3f} tc(exch whole s) {L[2]:.3f} s {L[3]:.3f} lsod {L[5]:.3f} n>=14:57 {L[4]}" if L else ""))
