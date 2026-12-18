"""Backs: docs/specs/SAMPLERS.md ZZWA. qa / qb vs the replayed whole-book qty at each read point in l3bk3's output."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D, B = sys.argv[1:3]
con = duckdb.connect()
con.sql(f"CREATE TEMP TABLE j AS SELECT w.qa sqa, w.qb sqb, b.*, CASE WHEN b.sid >= 600000 THEN 'SH' ELSE 'SZ' END m FROM (SELECT CAST(sid AS BIGINT) sid, CAST(round(rec_epoch * 1000) AS BIGINT) L, qa, qb FROM '{R}/ZZWA/{D}/sampler.parquet') w JOIN '{B}' b USING (sid, L) WHERE NOT isnan(w.qa)")
cols = ["aq", "bq"] + [f"{x}_{d}" for d in (-22, 0, 10, 22, 30, 50, 100, 1000) for x in ("qa", "qb", "qa0", "qb0")]
for c in cols:
    qc = chr(34) + c + chr(34); y = "sqa" if c.startswith(("aq", "qa")) else "sqb"
    print(c, "vs", y, con.sql(f"SELECT m, count(*), round(avg(CASE WHEN abs({y} - {qc}) <= 1e-9 * greatest({y}, 1) THEN 1 ELSE 0 END), 4) FROM j GROUP BY 1 ORDER BY 1").fetchall())
print("by label (qa_22):", con.sql("SELECT strftime(make_timestamp(L * 1000) + INTERVAL 8 HOUR, '%H:%M') t, round(avg(CASE WHEN abs(sqa - qa_22) <= 1e-9 * greatest(sqa, 1) THEN 1 ELSE 0 END), 3) FROM j GROUP BY 1 ORDER BY 2 LIMIT 6").fetchall())
