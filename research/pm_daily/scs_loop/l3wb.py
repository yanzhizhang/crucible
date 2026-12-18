"""Backs: docs/specs/SAMPLERS.md ZZWA. qa / qb vs the replayed whole-book ask / bid qty (l3bk2 output, read at the snapshot read)
and tq vs the cumulative trade qty (trades_day file; receive - 22 ms, auction included) and SCS ZZMS q. usage: <D> <l3bk2 parquet> <trades dir>"""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D, B, T = sys.argv[1:4]
con = duckdb.connect(); con.sql("SET threads=24")
con.sql(f"CREATE TEMP TABLE w AS SELECT CAST(sid AS BIGINT) sid, CAST(round(rec_epoch * 1000) AS BIGINT) L, qa, qb, tq, ds FROM '{R}/ZZWA/{D}/sampler.parquet'")
print("labels per sid:", con.sql("SELECT count(*) / count(DISTINCT sid), min(L % 86400000 / 1000), max(L % 86400000 / 1000) FROM w").fetchall())
con.sql(f"CREATE TEMP TABLE b AS SELECT sid, L, aq, bq, an, bn FROM '{B}'")
r = con.sql("""SELECT CASE WHEN w.sid >= 600000 THEN 'SH' ELSE 'SZ' END m, count(*), count(b.aq), round(avg(CASE WHEN abs(qa - aq) <= 1e-9 * greatest(qa, 1) THEN 1 ELSE 0 END), 4),
    round(avg(CASE WHEN abs(qb - bq) <= 1e-9 * greatest(qb, 1) THEN 1 ELSE 0 END), 4), round(median(qa / nullif(aq, 0)), 5), round(median(qb / nullif(bq, 0)), 5)
    FROM w LEFT JOIN b USING (sid, L) WHERE NOT isnan(qa) GROUP BY 1 ORDER BY 1""").fetchall()
print("qa/qb vs book aq/bq (n, joined, qa ok, qb ok, r50 qa, r50 qb):", r)
con.sql(f"CREATE TEMP TABLE t AS SELECT sid, lsod, qty FROM '{T}/trades_{D}.parquet' ORDER BY sid, lsod")
for sh in (0.0, 0.022, 0.05):
    con.sql(f"""CREATE OR REPLACE TEMP TABLE c AS SELECT sid, lsod - {sh} x, sum(qty) OVER (PARTITION BY sid ORDER BY lsod ROWS UNBOUNDED PRECEDING) cq FROM t""")
    r = con.sql("""SELECT CASE WHEN w.sid >= 600000 THEN 'SH' ELSE 'SZ' END m, round(avg(CASE WHEN tq = coalesce(c.cq, 0) THEN 1 ELSE 0 END), 4), round(median(tq / nullif(c.cq, 0)), 5)
        FROM w ASOF LEFT JOIN c ON w.sid = c.sid AND (w.L / 1000.0 + 8 * 3600) % 86400 >= c.x WHERE NOT isnan(tq) GROUP BY 1 ORDER BY 1""").fetchall()
    print(f"tq vs cum trade qty recv-{sh}:", r)
r = con.sql(f"""SELECT round(avg(CASE WHEN tq = z.q THEN 1 ELSE 0 END), 4), count(z.q) FROM w JOIN (SELECT CAST(sid AS BIGINT) sid, CAST(round(rec_epoch * 1000) AS BIGINT) L, q FROM '{R}/ZZMS/{D}/sampler.parquet') z USING (sid, L)""").fetchall()
print("tq == SCS ZZMS q:", r)
print("ds vs tq last:", con.sql("SELECT sid, max(ds), max(tq), max(tq) / max(ds) FROM w WHERE sid IN (1, 2, 600000, 600519) GROUP BY 1 ORDER BY 1").fetchall())
