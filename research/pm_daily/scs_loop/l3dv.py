"""Backs: docs/specs/SAMPLERS.md ZZAL SZ residual (book vs snapshot levels). Runs on 22 (XTP lake + SCS dailies under /work).
SZ ZZAL residual: replay one stock (l3bk2 rules) and compare our book with every snapshot's own 10 levels at its arrival;
print the first divergences and what kind of orders sit at the diverging prices. usage: l3dv.py <D> <sid>."""
import sys, duckdb, numpy as np
D, SID, WHICH = sys.argv[1], int(sys.argv[2]), sys.argv[3]; sys.argv = [sys.argv[0], D, "0"]
import l3bk2
X = l3bk2.X; st = "XSHE/szse_snap" if SID < 600000 else "XSHG/sse_snap"
cols = ", ".join([f"bid{k}_price, bid{k}_qty, bid{k}_orders, ask{k}_price, ask{k}_qty, ask{k}_orders" for k in range(1, 11)])
sn = duckdb.sql(f"SELECT first_local_ns // 1000 lus, timeNs // 1000000 ems, phase, totalBidQty, totalOfferQty, {cols} FROM '{X}/{st}/day={D}/data.parquet' WHERE securityId = {SID} ORDER BY 1").fetchnumpy()
res = []
PSC = 100 if SID < 600000 else 1000
def cont(si): return l3bk2.cont(int(sn['ems'][si]))
def hook(sid, si, bid, ask, orders, held, i):
    si = int(si)
    row = {}
    for sb, nm in ((bid, "bid"), (ask, "ask")):
        ps = sorted((p for p in sb.lv if p > 0), reverse=sb.buy)[:10]
        ours = [(p, sb.lv[p][0], sb.lv[p][1]) for p in ps]
        theirs = [(int(sn[f"{nm}{k}_price"][si]) // PSC, int(sn[f"{nm}{k}_qty"][si]), 0) for k in range(1, 11)]
        theirs = [t for t in theirs if t[0] > 0]
        row[nm] = (ours, theirs)
    res.append((si, row))
MODE = sys.argv_mode if hasattr(sys, 'argv_mode') else None
l3bk2.HOOK = hook if WHICH == 'recv' else None; l3bk2.HOOK2 = hook if WHICH == 'exch' else None
l3bk2.work([SID])
def t_(ems): s = (ems // 1000 + 8 * 3600) % 86400; return f"{s // 3600:02d}:{s // 60 % 60:02d}:{s % 60:02d}"
print("scale check (first continuous snapshot):", next(((t_(int(sn['ems'][si])), r['ask'][0][:2], r['ask'][1][:2]) for si, r in res if sn['phase'][si] and r['ask'][1]), None))
bad = 0; shown = 0
res = [(si, r) for si, r in res if cont(si)]; res.sort()
for si, r in res:
    for nm in ("bid", "ask"):
        o, t = r[nm]
        if [x[:2] for x in o] != [x[:2] for x in t]:
            bad += 1
            if shown < 12:
                k = next((j for j in range(min(len(o), len(t))) if o[j][:2] != t[j][:2]), min(len(o), len(t)))
                print(t_(int(sn["ems"][si])), sn["phase"][si], nm, "level", k + 1, "ours", o[max(0, k - 1):k + 2], "snap", t[max(0, k - 1):k + 2]); shown += 1
            break
print(f"snapshots with any top-10 (price, qty) difference: {bad} / {len(res)}")
by = {}
for si, r in res:
    h = t_(int(sn["ems"][si]))[:2]; d = any([x[:2] for x in r[n][0]] != [x[:2] for x in r[n][1]] for n in ("bid", "ask"))
    a = by.setdefault(h, [0, 0]); a[0] += d; a[1] += 1
print("by hour (diff / n):", {h: f"{a}/{b}" for h, (a, b) in sorted(by.items())})
from collections import Counter
kinds = Counter(); persist = Counter()
for si, r in res:
    for nm in ("bid", "ask"):
        o, t = r[nm]
        if [x[:2] for x in o] == [x[:2] for x in t]: kinds[nm, "same"] += 1; continue
        n = min(len(o), len(t))
        if [x[0] for x in o[:n]] == [x[0] for x in t[:n]]:
            kinds[nm, "same prices, qty differs"] += 1
            for (p, qo, _), (_, qt, _) in zip(o[:n], t[:n]):
                if qo != qt: persist[nm, p, qo - qt] += 1
        elif o and t and o[0][0] != t[0][0]: kinds[nm, "best price differs"] += 1
        else: kinds[nm, "inner level price differs"] += 1
print("diff kinds:", dict(kinds))
print("most persistent (side, price, ours - snap qty): count of snapshots:", persist.most_common(8))
