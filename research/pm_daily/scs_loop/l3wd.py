"""Backs: docs/specs/SAMPLERS.md ZZWA ds. ds vs CED SOD freeshare (the day's and the previous day's file). usage: <D> <SOD.nc> [<prev SOD.nc>]"""
import sys, numpy as np, xarray as xr, polars as pl
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]
w = pl.read_parquet(f"{R}/ZZWA/{D}/sampler.parquet").group_by("sid").agg(pl.col("ds").max()).with_columns(pl.col("sid").cast(pl.Int64))
for f in sys.argv[2:]:
    x = xr.open_dataset(f); print(f, list(x.data_vars)[:12], {k: v for k, v in x.sizes.items()})
    vn = [str(z) for z in x["V"].values]; print(" V:", vn, "S[:3]:", x["S"].values[:3])
    arr = x["x"].isel(D=-1, I=0).sel(V=x["V"].values[vn.index("freeshare")]).values.astype(float)
    codes = [int(str(c.decode() if isinstance(c, bytes) else c)[:6]) for c in x["S"].values]
    m = pl.DataFrame({"sid": codes, "fs": arr.astype(float)}).join(w, on="sid")
    print(" n", m.height, "exact", round(float((m["fs"] == m["ds"]).mean()), 4), "r50", float((m["ds"] / m["fs"]).median()), m.head(3).rows())
