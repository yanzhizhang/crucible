"""Backs: SZ open-decay offset. For day D, each alpha parquet against 224's alpha (from224): per exchange exact / pearson and
c(t) = cross-sectional mean (ours - 224) averaged in time buckets, to compare the TWE engine world with pmhost replays.
usage: ctprof.py <D> <label=alpha.parquet> ..."""
import glob, sys, polars as pl
D = sys.argv[1]
L = pl.read_parquet(sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))[0])
B = [("0930", 34200, 34260), ("0931-33", 34260, 34380), ("0933-35", 34380, 34500), ("0935-40", 34500, 34800), ("0940-50", 34800, 35400),
     ("0950-1000", 35400, 36000), ("1000-1030", 36000, 37800), ("1030-1130", 37800, 41400), ("1300-1400", 46800, 50400), ("1400-1457", 50400, 53820)]
k = lambda x: x.select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
print(f"{D} c(t) x1e5 per bucket: " + " ".join(b[0] for b in B))
for arg in sys.argv[2:]:
    lab, p = arg.split("=", 1)
    try: O = pl.read_parquet(p)
    except Exception as e: print(f" {lab}: {e}"); continue
    j = k(O).join(k(L), on=["sid", "k"], suffix="_l").with_columns(((pl.col("k") // 1000 + 8 * 3600) % 86400).alias("s"), (pl.col("alpha") - pl.col("alpha_l")).alias("r"))
    for ex, f in (("SH", pl.col("sid") >= 600000), ("SZ", pl.col("sid") < 600000)):
        x = j.filter(f); c = x.group_by("k", "s").agg(pl.col("r").mean().alias("c"))
        prof = []
        for _, a, b in B:
            v = c.filter((pl.col("s") >= a) & (pl.col("s") < b))["c"].mean()
            prof.append(f"{v * 1e5:+7.2f}" if v is not None else "    -  ")
        ex_ = x.filter(pl.col("r").abs() <= 1e-12).height / max(x.height, 1)
        print(f" {lab:<26} {ex} n {x.height:>7} exact {ex_:.4f} pearson {x.select(pl.corr('alpha', 'alpha_l')).item():.5f} | " + " ".join(prof))
