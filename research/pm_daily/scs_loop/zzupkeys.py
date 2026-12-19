"""Backs: FITTED_CONSTANTS / ZZUP SZ offset. Per board, our end state of D (engine_<D>.json.gz) against 224's sod/<D+1>.jz for
every ZZUP state key (pf / ps x sum / wgt / t and anything else under zzup): share within 1e-6, median |rel|, and for the
stocks where the Ema mean (sum / wgt) differs, which part drives it (sum only / wgt only / both / t).
usage: zzupkeys.py <engine.json.gz> <224 sod .jz> <label>"""
import gzip, json, sys
import numpy as np
def ld(p):
    with gzip.open(p) as f: d = json.load(f)
    return d["stocks"] if isinstance(d, dict) and isinstance(d.get("stocks"), dict) else d
def flat(x, pre=""):
    if isinstance(x, dict):
        for k, v in x.items(): yield from flat(v, f"{pre}.{k}" if pre else str(k))
    elif isinstance(x, (int, float)) and not isinstance(x, bool): yield pre, float(x)
def board(s):
    s = int(s)
    if s >= 688000: return "SH-STAR"
    if s >= 600000: return "SH-main"
    if s >= 300000: return "SZ-ChiNext"
    return "SZ-main"
e, j = ld(sys.argv[1]), ld(sys.argv[2]); lab = sys.argv[3]
fe = {s: {k: v for k, v in flat(v) if "zzup" in k.lower()} for s, v in e.items() if str(s).isdigit()}
fj = {s: {k: v for k, v in flat(v) if "zzup" in k.lower()} for s, v in j.items() if str(s).isdigit()}
keys = sorted({k for d in fj.values() for k in d})
rel = lambda a, b: abs(a - b) / max(abs(b), 1e-300)
print(f"== {lab}: stocks ours {len(fe)} / 224 {len(fj)}; keys {keys}")
for bd in ("SH-main", "SH-STAR", "SZ-main", "SZ-ChiNext"):
    ss = [s for s in fj if s in fe and board(s) == bd]
    if not ss: continue
    row = []
    for k in keys:
        r = np.array([rel(fe[s][k], fj[s][k]) for s in ss if k in fe[s] and k in fj[s]])
        if r.size: row.append(f"{k} {np.mean(r <= 1e-6):.3f}/{np.median(r):.1e}")
    print(f" {bd} n={len(ss)}: " + "; ".join(row))
    for m in ("pf", "ps"):
        ks, kw, kt = (next((k for k in keys if k.endswith(f"{m}.{x}")), None) for x in ("sum", "wgt", "t"))
        if not (ks and kw): continue
        drv = {"same": 0, "sum": 0, "wgt": 0, "both": 0}; tdiff = 0; dt = []
        for s in ss:
            a, b = fe[s], fj[s]
            if not all(k in a and k in b for k in (ks, kw)): continue
            if b[kw] == 0 or a[kw] == 0: continue
            if rel(a[ks] / a[kw], b[ks] / b[kw]) <= 1e-6: drv["same"] += 1; continue
            ds, dw = rel(a[ks], b[ks]) > 1e-6, rel(a[kw], b[kw]) > 1e-6
            drv["both" if ds and dw else "sum" if ds else "wgt" if dw else "same"] += 1
            if kt and kt in a and kt in b and a[kt] != b[kt]: tdiff += 1; dt.append(a[kt] - b[kt])
        dtm = f", t diff median {np.median(dt):+.3f}s" if dt else ""
        wr = np.array([fe[s][kw] / fj[s][kw] for s in ss if kw in fe[s] and kw in fj[s] and fj[s][kw]])
        if wr.size: dtm += f"; wgt ours/224 p10 {np.percentile(wr, 10):.4f} median {np.median(wr):.4f} p90 {np.percentile(wr, 90):.4f}"
        print(f"   {m} mean: same {drv['same']}, differs via sum-only {drv['sum']} / wgt-only {drv['wgt']} / both {drv['both']}; t differs {tdiff}{dtm}")
