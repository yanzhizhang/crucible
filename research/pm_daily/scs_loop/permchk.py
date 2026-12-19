"""Backs: SZ offset clock question. Are PM's day-end state rows attached to the wrong stocks? For every stock, PM's ZZUP
(pf.t, pf.sum, pf.wgt) in its replay dump against 224's for EVERY stock: which 224 stock it equals (1e-9 rel), and whether that is
the same sid, another sid (and its offset in the sorted sid list), or none. Also the same with the sid order of sids.txt.
usage: permchk.py <pm dump_end.jz> <224 sod next .jz> <sids.txt>"""
import gzip, json, sys
def ld(p):
    with gzip.open(p) as f: d = json.load(f)
    return d["stocks"] if isinstance(d, dict) and isinstance(d.get("stocks"), dict) else d
def flat(x, pre=""):
    if isinstance(x, dict):
        for k, y in x.items(): yield from flat(y, f"{pre}.{k}" if pre else str(k))
    elif isinstance(x, (int, float)) and not isinstance(x, bool): yield pre, float(x)
def key(v):
    d = {k.lower(): x for k, x in flat(v) if "zzup" in k.lower()}
    g = lambda e: next((x for k, x in d.items() if k.endswith(e)), None)
    k = (g("pf.t"), g("pf.sum"), g("ps.sum"))
    return None if None in k else (round(k[0], 3), float(f"{k[1]:.9g}"), float(f"{k[2]:.9g}"))
P, T = ld(sys.argv[1]), ld(sys.argv[2])
sid_order = [int(x) for x in open(sys.argv[3]).read().split()]
pos = {s: i for i, s in enumerate(sid_order)}
tk = {}
for s, v in T.items():
    if str(s).isdigit() and key(v): tk.setdefault(key(v), []).append(int(s))
srt = sorted(int(s) for s in T if str(s).isdigit()); spos = {s: i for i, s in enumerate(srt)}
res = {"same": 0, "other": 0, "none": 0, "nokey": 0}; offs = {}
ex = []
for s, v in P.items():
    if not str(s).isdigit(): continue
    k = key(v)
    if k is None: res["nokey"] += 1; continue
    m = tk.get(k, [])
    if int(s) in m: res["same"] += 1
    elif m:
        res["other"] += 1; o = m[0]
        d = (pos.get(o, -1) - pos.get(int(s), -1), spos.get(o, -1) - spos.get(int(s), -1)); offs[d] = offs.get(d, 0) + 1
        if len(ex) < 8: ex.append((int(s), o))
    else: res["none"] += 1
print("PM rows vs 224 rows by ZZUP (pf.t, pf.sum, ps.sum):", res)
print("offset (in sids.txt order, in sorted order) -> count:", sorted(offs.items(), key=lambda x: -x[1])[:10])
print("examples PM sid -> 224 sid with that state:", ex)
print("sids.txt n", len(sid_order), "first", sid_order[:6], "sorted?", sid_order == sorted(sid_order), "; PM rows", sum(1 for s in P if str(s).isdigit()), "224 rows", len(srt))
