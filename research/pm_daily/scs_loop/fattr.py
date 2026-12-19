"""Backs: docs/STATUS.md XJ (SZ break). Which of the 209 model inputs carry the SZ common offset c(t).
On the engine matrix (m209, XTP) for D: per feature, (1) the share of its variance that is common across SZ names at t
(cross-sectional mean's variance / total), same for SH; (2) corr of c(t) with the feature's SZ cross-sectional mean.
usage: fattr.py <D>"""
import glob, sys, polars as pl
D = sys.argv[1]
M = pl.read_parquet(f"/work/gt79x/E/c/m209/{D}.parquet"); print("matrix", M.shape, M.columns[:5], M.dtypes[:5])
sidc = next(c for c in ("sid", "securityId", "symbol") if c in M.columns)
tc = next(c for c in ("src_epoch", "ts", "k", "time", "label") if c in M.columns)
feats = [c for c in M.columns if c not in (sidc, tc) and M[c].dtype in (pl.Float32, pl.Float64, pl.Int32, pl.Int64)]
M = M.with_columns(pl.col(sidc).cast(pl.Int64).alias("sid"))
ep = M[tc].cast(pl.Float64); scale = 1000 if ep.max() < 1e11 else (1 if ep.max() < 1e14 else 1e-6)
M = M.with_columns((pl.col(tc).cast(pl.Float64) * scale).round().cast(pl.Int64).alias("k"))
key = lambda x: x.filter(pl.col("sid") < 600000).select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
fs = sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))
j = key(pl.read_parquet(f"/work/pmrun/ph/{D}xj/exec/alpha.parquet")).join(key(pl.read_parquet(fs[0])), on=["sid", "k"], suffix="_l").with_columns((pl.col("alpha_l") - pl.col("alpha")).alias("r"))
c = j.group_by("k").agg(pl.col("r").mean().alias("c"))
print("c keys", c.height, "matrix keys", M["k"].n_unique(), "overlap", c.join(M.select("k").unique(), on="k").height)
out = []
for ex, flt in (("SZ", pl.col("sid") < 600000), ("SH", pl.col("sid") >= 600000)):
    S = M.filter(flt).select("k", *[pl.col(f).cast(pl.Float64).fill_nan(None) for f in feats])
    mu = S.group_by("k").agg([pl.col(f).mean() for f in feats])
    tv = S.select([pl.col(f).var() for f in feats]).row(0); mv = mu.select([pl.col(f).var() for f in feats]).row(0)
    cm = mu.join(c, on="k") if ex == "SZ" else None
    for i, f in enumerate(feats):
        out.append((ex, f, (mv[i] / tv[i]) if tv[i] else float("nan"), cm.select(pl.corr(f, "c")).item() if cm is not None else None))
R = pl.DataFrame(out, schema=["ex", "f", "common", "corr_c"], orient="row")
w = R.filter(pl.col("ex") == "SZ").join(R.filter(pl.col("ex") == "SH").select("f", pl.col("common").alias("common_sh")), on="f")
print("features with common share > .5 (SZ | SH):"); print(w.filter((pl.col("common") > .5) | (pl.col("common_sh") > .5)).sort("common", descending=True).head(25))
print("top |corr(c, SZ mean of f)|:"); print(w.with_columns(pl.col("corr_c").abs().alias("a")).sort("a", descending=True, nulls_last=True).head(15).drop("a"))
