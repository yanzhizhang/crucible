"""Backs: docs/STATUS.md XJ (SZ break), shape of the SZ common offset c(t) = mean over SZ sids of (224 alpha - our XTP alpha).
Per day: sd / mean / share positive of c, alpha sd, lag-1 autocorr; where c's changes happen (1-, 5-, 30-min boundaries vs
elsewhere); then corr of c between days on time of day.  usage: cshape.py <D>..."""
import glob, sys, polars as pl
C = {}
key = lambda x: x.filter(pl.col("sid") < 600000).select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
for D in sys.argv[1:]:
    fs = sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))
    if not fs: print(D, "no 224 alpha"); continue
    j = key(pl.read_parquet(f"/work/pmrun/ph/{D}xj/exec/alpha.parquet")).join(key(pl.read_parquet(fs[0])), on=["sid", "k"], suffix="_l").with_columns((pl.col("alpha_l") - pl.col("alpha")).alias("r"))
    c = j.group_by("k").agg(pl.col("r").mean().alias("c")).sort("k").with_columns((((pl.col("k") // 1000) + 8 * 3600) % 86400).alias("tod"))
    c = c.with_columns(pl.col("c").diff().alias("dc"))
    tot = float((c["dc"] ** 2).sum())
    def at(m): return float(c.filter(pl.col("tod") % m == 0)["dc"].pow(2).sum()) / tot
    n = c.height
    print(f"{D}: n_t {n} | c sd {c['c'].std():.3g} mean {c['c'].mean():.3g} pos {(c['c'] > 0).mean():.2f} | alpha sd {j['alpha_l'].std():.3g} r sd {j['r'].std():.3g} | "
          f"ac1 {c.select(pl.corr(pl.col('c'), pl.col('c').shift(1))).item():.3f} | dc^2 share at 60s {at(60):.3f} (rows {(c['tod'] % 60 == 0).mean():.3f}) 300s {at(300):.3f} 1800s {at(1800):.3f}")
    q = c.group_by((pl.col("tod") // 1800) * 1800).agg(pl.col("c").mean()).sort("tod")
    print("   30-min means:", " ".join(f"{t // 3600:02d}{(t % 3600) // 60:02d}:{v * 1e5:+.1f}" for t, v in q.rows()), "(x1e-5)")
    C[D] = c.select("tod", pl.col("c").alias(D))
ds = list(C); m = C[ds[0]]
for d in ds[1:]: m = m.join(C[d], on="tod", how="inner")
print("corr of c across days on time of day (n", m.height, "):")
for a in ds: print("  ", a, " ".join(f"{m.select(pl.corr(a, b)).item():+.2f}" for b in ds))
