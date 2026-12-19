"""Backs: docs/STATUS.md XJ (SZ break). Is the SZ break a time-key shift in 224's answer? For SZ rows: exact share of our
replay vs 224 when 224's src_epoch is shifted by o ms (o in -50..50), the sub-second pattern of both, and row counts."""
import glob, sys, numpy as np, polars as pl
for D, run in [a.split(":") for a in sys.argv[1:]]:
    b = pl.read_parquet(sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))[0]).filter(pl.col("sid") < 600000)
    a = pl.read_parquet(f"/work/pmrun/ph/{D}{run}/exec/alpha.parquet").filter(pl.col("sid") < 600000)
    key = lambda x, o: x.select(pl.col("sid").cast(pl.Int64), ((pl.col("src_epoch") * 1000).round() + o).cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
    res = []
    for o in (-50, -30, -20, -10, -5, -3, -2, -1, 0, 1, 2, 3, 5, 10, 20, 30, 50):
        j = key(a, 0).join(key(b, o), on=["sid", "k"], suffix="_l"); res.append((o, j.height, round(float((j["alpha"] == j["alpha_l"]).mean()) if j.height else 0, 4)))
    fr = lambda x: (x["src_epoch"] * 1000).round().cast(pl.Int64) % 1000
    print(D, run, "rows ours", a.height, "224", b.height, "| ms-of-second top ours", fr(a).value_counts(sort=True).head(3).rows(), "224", fr(b).value_counts(sort=True).head(3).rows())
    print("   offset -> joined, exact:", res)
    j = key(a, 0).join(key(b, 0), on=["sid", "k"], suffix="_l"); d = (j["alpha"] - j["alpha_l"]).abs()
    print("   at 0: |d| p50", d.median(), "rel p50", float((d / j["alpha_l"].abs()).median()), "ratio ours/224 p50", float((j["alpha"] / j["alpha_l"]).median()))
