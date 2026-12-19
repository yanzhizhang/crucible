"""Backs: docs/specs/RECV_CUT.md (CUT2: is the sampler's receive cut one constant L + d, a band, or a feed seal?).
Per (stock, bin) cell, the feasible cut interval [lo, hi) that reproduces SCS's value exactly:
  ZZXC q: the running sum of SCS's bar volumes (09:30 label = opening auction) equals the cumulative qty of every trade received
          <= cut, so lo = receive time of the n-th trade, hi = that of the (n+1)-th, n where our cumulative qty equals it;
  ZZMS q: SCS's day volume = totalVolume of the last XTP snapshot received <= cut, so [first matching snapshot, next change).
Then: lo / hi vs L, per-bin intersection, late-cell clustering, and the exact rate of the candidate rules (a)-(d).
usage: cut2.py <D> <trades dir (trades_day.py --local-source xtp | datayes)> [noms: skip the ZZMS part, which reads the XTP lake]"""
import sys, numpy as np, polars as pl, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; X = "/work/tickaudit_lake_xtp/merged"; D, T = sys.argv[1:3]
ms = lambda v: np.round(v * 1000, 1)
tr = pl.read_parquet(f"{T}/trades_{D}.parquet").filter((pl.col("s") >= 33300) & (pl.col("s") < 53820)).sort("sid", "lsod")
tg = {int(s): g for (s,), g in tr.group_by(["sid"])}
allr = np.sort(tr["lsod"].to_numpy())  # every receive time (300 stocks), for burst counts
xc = pl.read_parquet(f"{R}/ZZXC/{D}/sampler.parquet").sort("sid", "rec_epoch")
cells = []
for (sid,), g in xc.group_by(["sid"]):
    sid = int(sid); t = tg.get(sid)
    if t is None: continue
    rt = t["lsod"].to_numpy(); et = t["s"].to_numpy(); cq = np.r_[0, np.cumsum(t["qty"].to_numpy())]
    L = np.round((g["rec_epoch"].to_numpy() + 8 * 3600) % 86400, 3); C = np.cumsum(np.nan_to_num(g["q"].to_numpy()))
    for l, c in zip(L, C):
        n = np.searchsorted(cq, c)
        if n >= len(cq) or cq[n] != c: cells.append((sid, l, np.nan, np.nan, np.nan, float(t["qty"].to_numpy()[et <= l].sum() == c))); continue
        lo = rt[n - 1] if n >= 1 else -np.inf; hi = rt[n] if n < len(rt) else np.inf
        A = rt[et <= l].max() if (et <= l).any() else -np.inf  # arrival of the last trade stamped <= L (this stock)
        E = cq[np.searchsorted(np.sort(et), l, side="right")] if False else t["qty"].to_numpy()[et <= l].sum()
        cells.append((sid, l, lo, hi, A, float(E == c)))
c = pl.DataFrame(cells, schema=["sid", "L", "lo", "hi", "A", "e_ok"], orient="row").with_columns(
    pl.when(pl.col("sid") >= 600000).then(pl.lit("SH")).otherwise(pl.lit("SZ")).alias("m"),
    ((pl.col("lo") - pl.col("L")) * 1000).alias("lo_ms"), ((pl.col("hi") - pl.col("L")) * 1000).alias("hi_ms"))
fe = c.filter(pl.col("lo").is_not_nan())
print(f"ZZXC {D}: cells {c.height}, feasible {fe.height} ({fe.height / c.height:.4f}); infeasible = no cumulative match")
for m in ("SH", "SZ"):
    f = fe.filter((pl.col("m") == m) & pl.col("lo_ms").is_finite() & pl.col("hi_ms").is_finite())
    print(f"  {m} lo-L ms p05/25/50/75/95 {np.percentile(f['lo_ms'], [5, 25, 50, 75, 95]).round(2).tolist()} | hi-L {np.percentile(f['hi_ms'], [5, 25, 50, 75, 95]).round(2).tolist()} | width p50 {np.median(f['hi_ms'] - f['lo_ms']):.1f}")
# 2. per-bin intersection
for m in ("SH", "SZ", "ALL"):
    f = fe if m == "ALL" else fe.filter(pl.col("m") == m)
    b = f.group_by("L").agg(pl.col("lo_ms").max().alias("mx_lo"), pl.col("hi_ms").min().alias("mn_hi"), pl.len().alias("n")).sort("L")
    emp = b.filter(pl.col("mx_lo") >= pl.col("mn_hi"))
    print(f"  {m}: bins {b.height}, empty intersection {emp.height}; non-empty bins' [max lo, min hi) ms p50 {b.filter(pl.col('mx_lo') < pl.col('mn_hi'))[['mx_lo', 'mn_hi']].median().rows()}")
    if m == "ALL": print("    empty bins (label, max lo, min hi):", [(f"{int(l) // 3600:02d}:{int(l) // 60 % 60:02d}", round(a, 1), round(z, 1)) for l, a, z, _ in emp.rows()[:12]])
# 3. late cells (need cut > L + 22 ms): by bin, exchange, burst
late = fe.with_columns((pl.col("lo_ms") > 22).alias("late"), (pl.col("hi_ms") <= 22).alias("early"))
print("  late share", late["late"].mean(), "early share", late["early"].mean())
lb = late.group_by("L").agg(pl.col("late").mean().alias("late"), pl.len().alias("n")).sort("late", descending=True)
print("  late share by bin, top 8:", [(f"{int(l) // 3600:02d}:{int(l) // 60 % 60:02d}", round(v, 3)) for l, v, _ in lb.head(8).rows()], "| bins with late>0:", (lb["late"] > 0).sum(), "of", lb.height)
print("  late by exchange:", late.group_by("m").agg(pl.col("late").mean()).sort("m").rows())
bins = np.unique(fe["L"].to_numpy()); burst = {l: int(np.searchsorted(allr, l + 0.05) - np.searchsorted(allr, l)) for l in bins}
bl = lb.with_columns(pl.col("L").replace_strict(burst, default=0).alias("burst"))
print("  corr(late share, events received in [L, L+50ms]) over bins:", round(np.corrcoef(bl["late"], bl["burst"])[0, 1], 3), "burst p50", np.median(list(burst.values())))
# 4. candidate rules
ok = lambda cut: float(np.mean((fe["lo"].to_numpy() <= cut) & (cut < fe["hi"].to_numpy())))
Lv = fe["L"].to_numpy(); Av = fe["A"].to_numpy(); mk = fe["m"].to_numpy()
best = max((ok(Lv + d / 1000), d) for d in range(0, 101))
print(f"  (a) constant d: best {best[1]} ms -> {best[0]:.4f}; d=22 -> {ok(Lv + .022):.4f}")
bd = {m: max((float(np.mean(((fe['lo'].to_numpy() <= Lv + d / 1000) & (Lv + d / 1000 < fe['hi'].to_numpy()))[mk == m])), d) for d in range(0, 101)) for m in ("SH", "SZ")}
print(f"  (b) d per exchange: {bd} -> {np.mean([bd['SH'][0]] * (mk == 'SH').sum() + [bd['SZ'][0]] * (mk == 'SZ').sum()):.4f}")
for d in (0, 10, 22):
    print(f"  (c) seal = max(L+{d}ms, arrival of this stock's last trade stamped <= L): {ok(np.maximum(Lv + d / 1000, Av)):.4f}")
# market-wide feed seal: arrival of the last trade (any of the 300 stocks) stamped <= L
ae = np.sort(tr["s"].to_numpy()); order = np.argsort(tr["s"].to_numpy(), kind="stable"); rmax = np.maximum.accumulate(tr["lsod"].to_numpy()[order])
mseal = {l: rmax[np.searchsorted(ae, l, side="right") - 1] for l in bins}
Ms = np.array([mseal[l] for l in Lv])
for d in (0, 22):
    print(f"  (c') seal = max(L+{d}ms, arrival of the market's last trade stamped <= L): {ok(np.maximum(Lv + d / 1000, Ms)):.4f}")
first_after = {}
for (sid,), g in tr.group_by(["sid"]):
    r = g["lsod"].to_numpy()
    for l in bins:
        i = np.searchsorted(r, l, side="right"); first_after.setdefault(l, []).append(r[i] if i < len(r) else np.inf)
for X_ in (50, 90, 99):
    cov = {l: np.percentile(v, X_) for l, v in first_after.items()}; Cv = np.array([cov[l] for l in Lv])
    print(f"  (d) coverage seal X={X_}%: {ok(Cv):.4f}; max(L+22ms, it): {ok(np.maximum(Lv + .022, Cv)):.4f}")
print("  (e) exchange time <= L (all cells, incl. receive-infeasible):", c.group_by("m").agg(pl.col("e_ok").mean()).sort("m").rows(), "all", round(c["e_ok"].mean(), 4))
if len(sys.argv) > 3 and sys.argv[3] == "noms": sys.exit(0)
# ZZMS q via XTP snapshots
con = duckdb.connect(); con.sql("SET threads=16")
sn = con.sql(f"""SELECT securityId sid, first_local_ns / 1e9 r, totalVolume * 1e-2 v, timeNs / 1e9 e FROM '{X}/XSHE/szse_snap/day={D}/data.parquet'
    UNION ALL SELECT securityId, first_local_ns / 1e9, totalVolume * 1e-3, timeNs / 1e9 FROM '{X}/XSHG/sse_snap/day={D}/data.parquet' ORDER BY 1, 2""").pl()
sg = {int(s): g for (s,), g in sn.group_by(["sid"])}
zm = pl.read_parquet(f"{R}/ZZMS/{D}/sampler.parquet"); out = []
for (sid,), g in zm.group_by(["sid"]):
    s_ = sg.get(int(sid))
    if s_ is None: continue
    r = (s_["r"].to_numpy() + 8 * 3600) % 86400; v = s_["v"].to_numpy(); e = (s_["e"].to_numpy() + 8 * 3600) % 86400; eo = np.argsort(e, kind="stable")
    for l, y in zip(np.round((g["rec_epoch"].to_numpy() + 8 * 3600) % 86400, 3), g["q"].to_numpy()):
        idx = np.nonzero(np.abs(v - y) <= 1e-6 * max(y, 1))[0]
        ev = [v[eo][np.searchsorted(e[eo], l + w, side="right") - 1] if np.searchsorted(e[eo], l + w, side="right") > 0 else 0.0 for w in (0.0, 2.999)]
        eok = [float(abs(x - y) <= 1e-6 * max(y, 1)) for x in ev]
        if not len(idx): out.append((int(sid), l, np.nan, np.nan, *eok)); continue
        i1 = idx[-1]; out.append((int(sid), l, r[idx[0]], r[i1 + 1] if i1 + 1 < len(r) else np.inf, *eok))
z = pl.DataFrame(out, schema=["sid", "L", "lo", "hi", "e0", "e3"], orient="row"); zf = z.filter(pl.col("lo").is_not_nan() & pl.col("hi").is_finite())
print(f"ZZMS {D}: cells {z.height}, feasible {zf.height / z.height:.4f}; lo-L ms p05/50/95 {np.percentile(ms(zf['lo'] - zf['L']), [5, 50, 95]).tolist()} hi-L {np.percentile(ms(zf['hi'] - zf['L']), [5, 50, 95]).tolist()}")
okz = lambda cut: float(np.mean((zf["lo"].to_numpy() <= cut) & (cut < zf["hi"].to_numpy())))
Lz = zf["L"].to_numpy(); bz = max((okz(Lz + d / 1000), d) for d in range(0, 101))
print(f"  (a) constant d best {bz[1]} ms -> {bz[0]:.4f}; d=22 -> {okz(Lz + .022):.4f}")
bb = zf.group_by("L").agg(pl.col("lo").max().alias("a"), pl.col("hi").min().alias("b")); print("  (e) snapshot exchange time <= L / < L+3s:", z.with_columns(pl.when(pl.col("sid") >= 600000).then(pl.lit("SH")).otherwise(pl.lit("SZ")).alias("m")).group_by("m").agg(pl.col("e0").mean(), pl.col("e3").mean()).sort("m").rows())
print(f"  (a) per exchange at d=22:", {m: round(float(np.mean(((zf['lo'].to_numpy() <= Lz + .022) & (Lz + .022 < zf['hi'].to_numpy()))[(zf['sid'].to_numpy() >= 600000) == (m == 'SH')])), 4) for m in ('SH', 'SZ')})
print(f"  bins {bb.height}, empty intersection {(bb['a'] >= bb['b']).sum()}")
