"""Backs: TWE. Our engine-chain alpha of D vs 224's alpha, per exchange: rows matched on (sid, src_epoch ms), exact share,
pearson, and the common offset c(t) = cross-sectional mean (ours - 224) per t over 09:30-10:00 (mean, sd). usage: twe_cmp.py <D> <alpha.parquet>"""
import glob, sys, polars as pl
D, A = sys.argv[1], sys.argv[2]
L = pl.read_parquet(sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))[0])
O = pl.read_parquet(A)
k = lambda x: x.select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
j = k(O).join(k(L), on=["sid", "k"], suffix="_l")
for ex, f in (("SH", pl.col("sid") >= 600000), ("SZ", pl.col("sid") < 600000)):
    x = j.filter(f); n = x.height
    ex_ = x.filter((pl.col("alpha") - pl.col("alpha_l")).abs() <= 1e-12).height
    pr = x.select(pl.corr("alpha", "alpha_l")).item()
    c = x.with_columns((pl.col("alpha") - pl.col("alpha_l")).alias("r")).group_by("k").agg(pl.col("r").mean().alias("c")) \
         .filter((((pl.col("k") // 1000) + 8 * 3600) % 86400) < 36000)
    print(f"{D} {ex}: n {n} (224 rows {L.filter(f).height}) exact {ex_ / max(n, 1):.4f} pearson {pr:.5f} c(t) 0930-1000 mean {c['c'].mean():.3g} sd {c['c'].std():.3g}")
