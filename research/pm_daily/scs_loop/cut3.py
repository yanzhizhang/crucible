"""Backs: docs/specs/RECV_CUT.md (CUT3: where in each bin the common receive cut lies, whether a stream event triggers it, and
what the edge bins' late cells need). Feasible cells as in cut2.py (ZZXC q via cumulative trade qty; ZZMS q via snapshot
totalVolume). Per bin: common interval [max lo, min hi) relative to L; seal = receive time of the first market-wide event
(XTP trades of the 300 + every XTP snapshot) at or after L + d, d = 0..25 ms, hit rate of that seal in the common interval
and per cell; late cells (lo > L + 22 ms) listed with their needed cut.
usage: cut3.py <D> <trades dir>"""
import sys, numpy as np, polars as pl, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; X = "/work/tickaudit_lake_xtp/merged"; D, T = sys.argv[1:3]
hm = lambda l: f"{int(l) // 3600:02d}:{int(l) // 60 % 60:02d}"
tr = pl.read_parquet(f"{T}/trades_{D}.parquet").filter((pl.col("s") >= 33300) & (pl.col("s") < 53820)).sort("sid", "lsod")
tg = {int(s): g for (s,), g in tr.group_by(["sid"])}
xc = pl.read_parquet(f"{R}/ZZXC/{D}/sampler.parquet").sort("sid", "rec_epoch"); cells = []
for (sid,), g in xc.group_by(["sid"]):
    sid = int(sid); t = tg.get(sid)
    if t is None: continue
    rt = t["lsod"].to_numpy(); cq = np.r_[0, np.cumsum(t["qty"].to_numpy())]
    for l, c in zip(np.round((g["rec_epoch"].to_numpy() + 8 * 3600) % 86400, 3), np.cumsum(np.nan_to_num(g["q"].to_numpy()))):
        n = np.searchsorted(cq, c)
        if n < len(cq) and cq[n] == c: cells.append(("XC", sid, l, rt[n - 1] if n >= 1 else -np.inf, rt[n] if n < len(rt) else np.inf))
con = duckdb.connect(); con.sql("SET threads=16")
sn = con.sql(f"""SELECT securityId sid, first_local_ns / 1e9 r, totalVolume * 1e-2 v FROM '{X}/XSHE/szse_snap/day={D}/data.parquet'
    UNION ALL SELECT securityId, first_local_ns / 1e9, totalVolume * 1e-3 FROM '{X}/XSHG/sse_snap/day={D}/data.parquet' ORDER BY 1, 2""").pl()
allsnap = np.sort((sn["r"].to_numpy() + 8 * 3600) % 86400)
sg = {int(s): g for (s,), g in sn.group_by(["sid"])}
zm = pl.read_parquet(f"{R}/ZZMS/{D}/sampler.parquet")
for (sid,), g in zm.group_by(["sid"]):
    s_ = sg.get(int(sid))
    if s_ is None: continue
    r = (s_["r"].to_numpy() + 8 * 3600) % 86400; v = s_["v"].to_numpy()
    for l, y in zip(np.round((g["rec_epoch"].to_numpy() + 8 * 3600) % 86400, 3), g["q"].to_numpy()):
        idx = np.nonzero(np.abs(v - y) <= 1e-6 * max(y, 1))[0]
        if len(idx): cells.append(("MS", int(sid), l, r[idx[0]], r[idx[-1] + 1] if idx[-1] + 1 < len(r) else np.inf))
c = pl.DataFrame(cells, schema=["fam", "sid", "L", "lo", "hi"], orient="row").with_columns(((pl.col("lo") - pl.col("L")) * 1000).alias("lo_ms"), ((pl.col("hi") - pl.col("L")) * 1000).alias("hi_ms"))
stream = np.unique(np.r_[allsnap, np.sort(tr["lsod"].to_numpy())])
for fam in ("XC", "MS"):
    f = c.filter(pl.col("fam") == fam)
    b = f.group_by("L").agg(pl.col("lo_ms").max().alias("a"), pl.col("hi_ms").min().alias("b"), pl.len().alias("n")).sort("L").with_columns((pl.col("b") - pl.col("a")).alias("w"))
    ne = b.filter(pl.col("w") > 0)
    print(f"== {fam} {D}: bins {b.height}, non-empty {ne.height}; common [lo, hi) ms: lo p05/50/95 {np.percentile(ne['a'], [5, 50, 95]).round(2).tolist()} hi {np.percentile(ne['b'], [5, 50, 95]).round(2).tolist()} width min/p50 {ne['w'].min():.2f}/{ne['w'].median():.2f}, under 1 ms: {(ne['w'] < 1).sum()}")
    print("   corr(lo, time of day)", round(np.corrcoef(ne["L"], ne["a"])[0, 1], 3), "| corr(hi, time)", round(np.corrcoef(ne["L"], ne["b"])[0, 1], 3))
    if fam == "XC": print("   per bin (label lo hi w):", " ".join(f"{hm(l)}[{a:.1f},{z:.1f})" for l, a, z, _, _ in b.rows()))
    else: print("   narrowest 12 bins:", " ".join(f"{hm(l)}:{l % 60:.0f}[{a:.1f},{z:.1f})" for l, a, z, _, _ in ne.sort("w").head(12).rows()))
    # 2. stream-triggered seal
    Lb = b["L"].to_numpy(); A = b["a"].to_numpy() / 1000; B = b["b"].to_numpy() / 1000
    Lc = f["L"].to_numpy(); lo = f["lo"].to_numpy(); hi = f["hi"].to_numpy(); res = []
    for d in range(0, 26):
        sb = stream[np.minimum(np.searchsorted(stream, Lb + d / 1000), len(stream) - 1)] - Lb
        sc = stream[np.minimum(np.searchsorted(stream, Lc + d / 1000), len(stream) - 1)]
        res.append((d, round(float(np.mean((sb >= A) & (sb < B))), 4), round(float(np.mean((lo <= sc) & (sc < hi))), 4)))
    print("   seal = first stream event >= L+d: (d, bins in common interval, cells exact):", res[::2] + [res[-1]])
    print("   for reference, constant L+d cells exact:", [(d, round(float(np.mean((lo <= Lc + d / 1000) & (Lc + d / 1000 < hi))), 4)) for d in (20, 21, 22, 23, 24, 25)])
    # 3. late cells in edge bins
    late = f.filter(pl.col("lo_ms") > 22)
    print(f"   late cells {late.height} of {f.height}; by bin:", late.group_by("L").len().sort("len", descending=True).head(8).with_columns(pl.col("L").map_elements(hm, return_dtype=pl.Utf8)).rows())
    for l in (34200, 41400, 47100, 53700, 54000):
        x = late.filter(pl.col("L").round(0) == l).sort("lo_ms")
        if x.height: print(f"   {hm(l)} late:", " ".join(f"{s}[{a:.0f},{z:.0f})" for s, a, z in x.select("sid", "lo_ms", "hi_ms").rows()[:14]))
