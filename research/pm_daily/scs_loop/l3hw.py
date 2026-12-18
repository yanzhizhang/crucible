"""Backs: docs/specs/SAMPLERS.md ZZHL (per-row x_k, read at the cut). Runs on 22 (XTP lake + SCS dailies under /work).
ZZHL implied per-row count x_k = k y_k - (k-1) y_(k-1): where in our event stream does our bid count equal it?"""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]
con = duckdb.connect()
con.sql(f"""CREATE TEMP TABLE j AS SELECT b.sid, b.L, b.bn c, b.wc, b.w0, b.wl, b.wlo, s.n y, CASE WHEN b.sid >= 600000 THEN 'SH' ELSE 'SZ' END m, row_number() OVER (PARTITION BY b.sid ORDER BY b.L) k
    FROM '{R}/ZZHL/{D}/sampler.parquet' s JOIN '/work/gt79x/E/c/l3bk/{D}_r0.parquet' b ON CAST(s.sid AS BIGINT) = b.sid AND CAST(round(s.rec_epoch*1000) AS BIGINT) = b.L""")
con.sql("CREATE TEMP TABLE x AS SELECT *, round(k * y - (k - 1) * coalesce(lag(y) OVER (PARTITION BY sid ORDER BY L), 0)) xi FROM j")
# state after events [0, lo+t-1) is wc[t]; event (lo+t-1) received at wl[t] (wl starts at event lo-1)
con.sql("""CREATE TEMP TABLE h AS SELECT m, sid, L, list(o ORDER BY abs(o)) os, list(tp ORDER BY abs(o)) tps, list(tn ORDER BY abs(o)) tns FROM
   (SELECT m, sid, L, w0 + t - 1 o, wl[t] tp, wl[t + 1] tn FROM x, range(1, 602) r(t) WHERE t <= len(wc) AND wc[t] = xi) GROUP BY ALL""")
print("any match / at snapshot read:", con.sql("SELECT x.m, count(*), round(avg(CASE WHEN h.os IS NOT NULL THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN list_contains(h.os, 0) THEN 1 ELSE 0 END), 4) FROM x LEFT JOIN h USING (sid, L) GROUP BY 1 ORDER BY 1").fetchall())
print("nearest offset quantiles:", con.sql("SELECT m, quantile_cont(os[1], [.05, .25, .5, .75, .95]) FROM h GROUP BY 1").fetchall())
for d in (-3000, -2000, -1000, -500, 0, 22, 100, 500, 1000, 2000, 3000):
    print(f" count read at recv L{d:+d} ms:", con.sql(f"SELECT m, round(avg(CASE WHEN list_bool_or(list_transform(list_zip(tps, tns), z -> (z[1] IS NULL OR z[1] < {d} * 1000) AND (z[2] IS NULL OR z[2] >= {d} * 1000))) THEN 1 ELSE 0 END), 4) FROM h GROUP BY 1 ORDER BY 1").fetchall())
con.sql("""CREATE TEMP TABLE cc AS SELECT x.*, (SELECT max(wc[t]) FROM range(1, 602) r(t) WHERE t <= len(wc) AND (wl[t] IS NULL OR wl[t] < 22000) AND (wl[t + 1] IS NULL OR wl[t + 1] >= 22000)) c22 FROM x""")
con.sql("CREATE TEMP TABLE ff AS SELECT *, avg(c22) OVER (PARTITION BY sid ORDER BY L ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW) e FROM cc")
print("ZZHL n = running mean of the bid count at L+22 (exact / 1e-12 / 1e-9 / 1e-6 / 1e-3 / r50):", con.sql("""SELECT m, count(*), round(avg(CASE WHEN y = e THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - e) <= 1e-12 * y THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - e) <= 1e-9 * y THEN 1 ELSE 0 END), 4),
    round(avg(CASE WHEN abs(y - e) <= 1e-6 * y THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - e) <= 1e-3 * y THEN 1 ELSE 0 END), 4), round(median(y / e), 7) FROM ff GROUP BY 1 ORDER BY 1""").fetchall())
print("  instant c22 = implied x:", con.sql("SELECT m, round(avg(CASE WHEN c22 = xi THEN 1 ELSE 0 END), 4) FROM ff GROUP BY 1 ORDER BY 1").fetchall())
print("  sids fully exact (all rows within 1e-9):", con.sql("SELECT m, count(*) FILTER (WHERE ok), count(*) FROM (SELECT m, sid, bool_and(abs(y - e) <= 1e-9 * y) ok FROM ff GROUP BY ALL) GROUP BY 1").fetchall())
