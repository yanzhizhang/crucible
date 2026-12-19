"""Backs: docs/STATUS.md SZB. Per exchange (SZ / SH): the common offset curve (run - our xj run, cross-sectional mean per t)
for 224 and for each existing variant replay of D, over 09:30-10:00: mean, sd, corr with 224's curve of the same exchange.
usage: cex.py <D> <variant suffix>..."""
import glob, sys, polars as pl
D, V = sys.argv[1], sys.argv[2:]
def key(x, ex):
    f = pl.col("sid") < 600000 if ex == "SZ" else pl.col("sid") >= 600000
    return x.filter(f).select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
rd = lambda p: pl.read_parquet(p)
B = rd(f"/work/pmrun/ph/{D}xj/exec/alpha.parquet"); L = rd(sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))[0])
for ex in ("SZ", "SH"):
    b = key(B, ex)
    def cv(o):
        j = b.join(key(o, ex), on=["sid", "k"], suffix="_o").with_columns((pl.col("alpha_o") - pl.col("alpha")).alias("r"))
        return j.group_by("k").agg(pl.col("r").mean().alias("c")).filter((((pl.col("k") // 1000) + 8 * 3600) % 86400) < 36000)
    c = cv(L); print(f"{ex} 224: mean {c['c'].mean():.3g} sd {c['c'].std():.3g}")
    for v in V:
        o = cv(rd(f"/work/pmrun/ph/{D}{v}/exec/alpha.parquet")); m = o.join(c, on="k", suffix="_l")
        print(f"   {ex} {v}: mean {o['c'].mean():.3g} sd {o['c'].std():.3g} corr {m.select(pl.corr('c', 'c_l')).item():.3f}")
