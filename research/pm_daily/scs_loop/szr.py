"""Backs: docs/specs/SAMPLERS.md ZZWA / ZZAL SZ residual. SZ ZZWA residual: size of the miss (SCS qa - our replayed qa at L + 22 ms) on SZ rows. TDF .6g wan-share rounding of an
order of q shares moves it by < 5e-6 q (q >= 1e6 only), so a rounding cause gives small, non-100-multiple diffs."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D, B = sys.argv[1:3]
con = duckdb.connect(); print(con.sql(f"DESCRIBE SELECT * FROM '{B}'").fetchall()[:20])
con.sql(f"CREATE TEMP TABLE j AS SELECT w.sid, w.L, w.qa sqa, w.qb sqb, b.qa_22 oqa, b.qb_22 oqb FROM (SELECT CAST(sid AS BIGINT) sid, CAST(round(rec_epoch * 1000) AS BIGINT) L, qa, qb FROM '{R}/ZZWA/{D}/sampler.parquet') w JOIN '{B}' b USING (sid, L) WHERE w.sid < 600000 AND NOT isnan(w.qa)")
for s, o in (("sqa", "oqa"), ("sqb", "oqb")):
    print(s, con.sql(f"""SELECT count(*), avg(CASE WHEN {s} = {o} THEN 1 ELSE 0 END) ex,
        quantile_cont(abs({s} - {o}), [0.5, 0.9, 0.99]) FILTER (WHERE {s} <> {o}),
        avg(CASE WHEN ({s} - {o}) % 100 = 0 THEN 1 ELSE 0 END) FILTER (WHERE {s} <> {o}) m100,
        avg(CASE WHEN abs({s} - {o}) < 1e-5 * {s} THEN 1 ELSE 0 END) FILTER (WHERE {s} <> {o}) tiny,
        avg(CASE WHEN {s} > {o} THEN 1 ELSE 0 END) FILTER (WHERE {s} <> {o}) scs_more FROM j""").fetchall())
    print("  worst sids", con.sql(f"SELECT sid, avg(CASE WHEN {s} = {o} THEN 1 ELSE 0 END) ex, count(*) n, median({s} - {o}) FROM j GROUP BY sid ORDER BY ex LIMIT 8").fetchall())
