"""Backs: docs/STATUS.md XJ (SZ break). Residual r = 224 SZ alpha - our SZ alpha per (sid, t). Common offset c(t) = the
cross-sectional mean of r over SZ sids at t. (a) c(t) on the XTP run vs the DataYes run: corr, share of r's variance in c.
(b) corr of c(t) and dc(t) with the SZ index's return and turnover since the open (lake szse_index 399001 / 399300 / 399905),
and per SZ board (00 main / 002 / 30x).  usage: szres.py <D> <DataYes run suffix>"""
import glob, sys, numpy as np, polars as pl
D, DY = sys.argv[1:3]; X = "/work/tickaudit_lake_xtp/merged"
b = pl.read_parquet(sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))[0])
key = lambda x: x.filter(pl.col("sid") < 600000).select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
B = key(b); C = {}
for nm, run in (("XTP", "xj"), ("DY", DY)):
    j = key(pl.read_parquet(f"/work/pmrun/ph/{D}{run}/exec/alpha.parquet")).join(B, on=["sid", "k"], suffix="_l").with_columns((pl.col("alpha_l") - pl.col("alpha")).alias("r"))
    c = j.group_by("k").agg(pl.col("r").mean().alias("c")).sort("k"); jj = j.join(c, on="k")
    share = 1 - float((jj["r"] - jj["c"]).var() / jj["r"].var()); C[nm] = c
    brd = j.with_columns(pl.when(pl.col("sid") >= 300000).then(pl.lit("30x")).when(pl.col("sid") >= 2000).then(pl.lit("002")).otherwise(pl.lit("00main")).alias("bd")).group_by("bd", "k").agg(pl.col("r").mean().alias("cb")).join(c, on="k")
    bc = brd.group_by("bd").agg(pl.corr("cb", "c").alias("corr_with_c"), pl.col("cb").std().alias("sd")).sort("bd").rows()
    print(f"{D} {nm}: rows {j.height}, r sd {j['r'].std():.3g}, c sd {c['c'].std():.3g}, share of r var in c {share:.3f}, c mean {c['c'].mean():.3g} | per board {[(x, round(y, 3), round(z, 6)) for x, y, z in bc]}")
cc = C["XTP"].join(C["DY"], on="k", suffix="_dy")
print(f"(a) corr c_XTP vs c_DY {cc.select(pl.corr('c', 'c_dy')).item():.4f}, sd of difference {(cc['c'] - cc['c_dy']).std():.3g}")
ix = pl.read_parquet(f"{X}/XSHE/szse_index/day={D}/data.parquet"); print("index cols", ix.columns[:14])
idc = next(c for c in ("securityId", "sid", "code") if c in ix.columns); pc = next(c for c in ("lastIdx", "lastPx", "last", "lastPrice", "close") if c in ix.columns)
tc = next(c for c in ("timeNs", "ts", "time") if c in ix.columns); vc = next((c for c in ("totalValueTrade", "totalAmount", "amount", "totalValue") if c in ix.columns), None)
c = C["XTP"].with_columns((pl.col("k") * 1_000_000).alias("tn")).sort("tn")
for code in (399001, 399300, 399905, 399006):
    s = ix.filter(pl.col(idc).cast(pl.Int64) == code).select(pl.col(tc).cast(pl.Int64).alias("tn"), pl.col(pc).cast(pl.Float64).alias("p"), *( [pl.col(vc).cast(pl.Float64).alias("v")] if vc else [])).sort("tn")
    if s.height == 0: continue
    p0 = s["p"].filter(s["p"] > 0)[0]; m = c.join_asof(s, on="tn").drop_nulls("p").with_columns((pl.col("p") / p0 - 1).alias("ret"), pl.col("c").diff().alias("dc"), (pl.col("p") / pl.col("p").shift(1) - 1).alias("dret"))
    out = [f"corr(c, ret since open) {m.select(pl.corr('c', 'ret')).item():.3f}", f"corr(dc, 3s ret) {m.drop_nulls().select(pl.corr('dc', 'dret')).item():.3f}"]
    if vc: out.append(f"corr(c, turnover since open) {m.select(pl.corr('c', 'v')).item():.3f}")
    print(f"(b) {code}: n {m.height} " + " | ".join(out))
