"""Backs: docs/specs/SAMPLERS.md ZZGW / ZZUG / ZZVC / ZZQI. The book families are their consumer factor's own state
(hstats_dump_daily.py): the engine dump (A2 runs r1..r4, CRUCIBLE_*_DUMP) read at each SCS label, vs the SCS daily
(oracle, same XTP input). Read at the last dump row with s <= label (exchange second) and, if present, lsod <= label.
usage: bkfam.py <D> <dump dir with r1..r4> [s | lsod] [offset s added to the label, e.g. 0.022 with lsod]"""
import sys, numpy as np, polars as pl
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D, DUMP = sys.argv[1:3]; CLK = sys.argv[3] if len(sys.argv) > 3 else "s"; OFS = float(sys.argv[4]) if len(sys.argv) > 4 else 0.0
MAP = {"ZZGW": [("r1", f"zzfq.{c}", f) for c, f in zip("abcdef", ("qab", "qa", "qb", "nab", "na", "nb"))],
       "ZZUG": [("r1", f"zzuc.{c}", f) for c, f in zip("abcdef", ("ab", "a", "b", "cd", "c", "d"))],
       "ZZVC": [("r1", f"zzhi2.{c}", f) for c, f in zip("abcdefghi", ("ab", "a", "b", "ef", "e", "f", "cd", "c", "d"))],
       "ZZQI": [("r1", f"zzie.{c}", f) for c, f in zip("abc", ("ab", "a", "b"))] + [("r2", f"zzie.{c}", f) for c, f in zip("abc", ("cd", "c", "d"))]
               + [("r3", "zzie.a", "s"), ("r4", "zzie.a", "m")]}
runs = {}
for r in ("r1", "r2", "r3", "r4"):
    try: runs[r] = pl.read_parquet(f"{DUMP}/{r}/{D}.parquet")
    except Exception as e: print(r, "missing", e)
print("r1 columns", [c for c in runs["r1"].columns][:40])
for fam, cols in MAP.items():
    w = pl.read_parquet(f"{R}/{fam}/{D}/sampler.parquet").with_columns(pl.col("sid").cast(pl.Int64), ((pl.col("rec_epoch") + 8 * 3600) % 86400 + OFS).alias("lab")).sort("sid", "lab")
    res = []
    for r, c, f in cols:
        if r not in runs or c not in runs[r].columns or f not in w.columns: res.append(f"{f}:-"); continue
        d = runs[r].select(pl.col("sid").cast(pl.Int64), pl.col(CLK).cast(pl.Float64).alias("s"), pl.col(c).alias("v")).sort("sid", "s")
        j = w.select("sid", pl.col("lab").cast(pl.Float64), pl.col(f).alias("y")).sort("sid", "lab").join_asof(d, left_on="lab", right_on="s", by="sid", strategy="backward")
        j = j.filter(pl.col("y").is_not_nan() & pl.col("v").is_not_null())
        y, v = j["y"].to_numpy(), j["v"].to_numpy()
        ex = np.mean(y == v); r6 = np.mean(np.abs(y - v) <= 1e-6 * np.maximum(np.abs(y), 1)); ratio = np.nanmedian(v / np.where(y == 0, np.nan, y))
        res.append(f"{f}: ex {ex:.3f} 1e-6 {r6:.3f} v/y {ratio:.4g} n {len(y)}")
    print(fam, " | ".join(res), flush=True)
