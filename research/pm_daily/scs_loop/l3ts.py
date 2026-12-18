"""Backs: docs/specs/SAMPLERS.md ZZXC n / ZZTS q (sequential sum). Runs on 22 (XTP lake + SCS dailies under /work).
ZZXC n / ZZTS q bit-exactness: per (sid, bar) sum of trade amounts in different float orders vs SCS. Uses trades_day's file
(amt = price x qty as written there) and the raw lake price / qty to rebuild amt in other float forms."""
import sys, math, duckdb, numpy as np, polars as pl
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]; T = sys.argv[2]
t = pl.read_parquet(f"{T}/trades_{D}.parquet").filter((pl.col("s") >= 34200) & (pl.col("s") < 53820))
ENDS = np.array([34200 + 300 * k for k in range(1, 25)] + [46800 + 300 * k for k in range(1, 25)], dtype=np.float64)
x = t["lsod"].to_numpy() - 0.022; x = np.where((x > 41400) & (x <= 41460), 41400, x)
k = np.searchsorted(ENDS, x, side="left")
t = t.with_columns(pl.Series("k", k), pl.Series("x", x)).filter((pl.col("k") < len(ENDS)) & (((pl.col("x") > 34200) & (pl.col("x") <= 41400)) | ((pl.col("x") > 46800) & (pl.col("x") <= 54000))))
t = t.with_row_index("ord")
px = t["amt"].to_numpy() / t["qty"].to_numpy()
pxr = np.round(px, 3)  # prices are on a 0.01 tick; 3 dp safe for both scales
t = t.with_columns(pl.Series("a_round", pxr * t["qty"].to_numpy()), pl.Series("a_f32", (pxr.astype(np.float32) * t["qty"].to_numpy().astype(np.float32)).astype(np.float64)))
lab = {i: f"{int(e) // 3600:02d}:{int(e) // 60 % 60:02d}:00" for i, e in enumerate(ENDS)}
res = {}
for (sid, kk), g in t.sort("ord").group_by(["sid", "k"], maintain_order=True):
    a = g["amt"].to_numpy(); b = g["side"].to_numpy(); ar = g["a_round"].to_numpy(); af = g["a_f32"].to_numpy(); q = g["qty"].to_numpy()
    def seq(v):
        s = 0.0
        for z in v: s += z
        return s
    m = b == 1
    res[(int(sid), lab[int(kk)])] = {"n_seq": seq(a), "n_np": float(np.sum(a)), "n_fsum": math.fsum(a), "n_round_seq": seq(ar), "n_f32": seq(af),
        "n_lsod": seq(a[np.argsort(g["lsod"].to_numpy(), kind="stable")]), "ts_seq": seq(a[m]), "ts_round_seq": seq(ar[m]), "ts_fsum": math.fsum(a[m]), "ts_np": float(np.sum(a[m]))}
rows = [dict(sid=s, lab=l, **v) for (s, l), v in res.items()]
con = duckdb.connect(); con.register("o", pl.DataFrame(rows))
for fam, f, cols in (("ZZXC", "n", ("n_seq", "n_np", "n_fsum", "n_round_seq", "n_f32", "n_lsod")), ("ZZTS", "q", ("ts_seq", "ts_round_seq", "ts_fsum", "ts_np"))):
    con.sql(f"""CREATE OR REPLACE TEMP TABLE j AS SELECT o.*, s.{f} y, CASE WHEN o.sid >= 600000 THEN 'SH' ELSE 'SZ' END m FROM '{R}/{fam}/{D}/sampler.parquet' s JOIN o ON CAST(s.sid AS BIGINT) = o.sid
        AND o.lab = strftime(make_timestamp(CAST(round(s.rec_epoch * 1e6) AS BIGINT)) + INTERVAL 8 HOUR, '%H:%M:%S')""")
    base = con.sql(f"SELECT m, count(*) FROM j WHERE abs(y - {cols[2]}) <= 1e-6 * greatest(y, 1) GROUP BY 1 ORDER BY 1").fetchall()
    print(fam, f, "rows within 1e-6 of fsum:", base)
    for c in cols:
        print("  ", c, con.sql(f"SELECT m, round(avg(CASE WHEN y = {c} THEN 1 ELSE 0 END), 4) FROM j WHERE abs(y - n_fsum) <= 1e-6 * greatest(y, 1) OR '{fam}' = 'ZZTS' AND abs(y - ts_fsum) <= 1e-6 * greatest(y, 1) GROUP BY 1 ORDER BY 1").fetchall())
