"""Backs: docs/STATUS.md XJ (SZ break: feed or not). la split by exchange: replay alpha vs 224 answer (la.py's join on sid, rint(src_epoch * 1e5)), SH / SZ exact + pearson,
for the XTP run (ph/<D>xj) and every DataYes run dir found (ph/<D>, ph/<D>_v0, ph/<D>_sc0)."""
import glob, os, sys, numpy as np, polars as pl
def prep(x):
    tc = next(c for c in ("src_epoch", "epoch", "ts", "time") if c in x.columns); vc = next(c for c in ("alpha", "pred", "value", "signal") if c in x.columns)
    return x.select(pl.col("sid").cast(pl.Int64), (pl.col(tc).cast(pl.Float64) * 1e5).round().cast(pl.Int64).alias("k"), pl.col(vc).cast(pl.Float64).alias("v"))
for D in sys.argv[1:]:
    lv = sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))
    if not lv: print(D, "no answer"); continue
    b = prep(pl.read_parquet(lv[0]))
    for tag in ("xj", "", "_v0", "_sc0"):
        p = f"/work/pmrun/ph/{D}{tag}/exec/alpha.parquet"
        if not os.path.exists(p): continue
        j = prep(pl.read_parquet(p)).join(b, on=["sid", "k"], suffix="_l")
        out = []
        for m, f in (("SH", pl.col("sid") >= 600000), ("SZ", pl.col("sid") < 600000)):
            x = j.filter(f); d = (x["v"] - x["v_l"]).abs().to_numpy()
            out.append(f"{m} exact {np.mean(d == 0):.4f} pearson {np.corrcoef(x['v'], x['v_l'])[0, 1]:.5f} n {x.height}")
        print(f"{D} {'XTP' if tag == 'xj' else 'DY' + tag:7s} " + " | ".join(out), flush=True)
