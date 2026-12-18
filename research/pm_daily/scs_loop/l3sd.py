"""Backs: docs/specs/SAMPLERS.md ZZAL SZ residual (stream shift, snapshot choice). Runs on 22 (XTP lake + SCS dailies under /work).
ZZAL an/bn: read the book at the snapshot's receive time + ds (order streams shifted vs the snapshot stream); score per ds."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]
con = duckdb.connect()
for side, f, w in (("ask", "an", "wa"), ("bid", "bn", "wb")):
    con.sql(f"""CREATE OR REPLACE TEMP TABLE x AS SELECT b.sid, b.L, b.sl, b.sl_prev, b.sl_next, b.sl_newt, b.sl_newv, b.sdup, b.wl, b.{w} wv, s.{f} y, CASE WHEN b.sid >= 600000 THEN 'SH' ELSE 'SZ' END m
        FROM '{R}/ZZAL/{D}/sampler.parquet' s JOIN '/work/gt79x/E/c/l3bk/{D}_r0.parquet' b ON CAST(s.sid AS BIGINT) = b.sid AND CAST(round(s.rec_epoch*1000) AS BIGINT) = b.L WHERE b.sl IS NOT NULL""")
    for ds in ():
        r = con.sql(f"""SELECT m, round(avg(CASE WHEN ok THEN 1 ELSE 0 END), 4) FROM (SELECT m, sid, L, bool_or(abs(wv[t] - y) <= 1e-6 * y) ok FROM x, range(1, 602) r(t)
            WHERE t <= len(wv) AND (wl[t] IS NULL OR wl[t] <= sl + {ds * 1000}) AND (wl[t + 1] IS NULL OR wl[t + 1] > sl + {ds * 1000}) GROUP BY ALL) GROUP BY 1 ORDER BY 1""").fetchall()
        print(side, f"ds {ds:+d} ms", r, flush=True)
    for col in ("sl", "sl_prev", "sl_next", "sl_newt", "sl_newv"):
        r = con.sql(f"""SELECT m, round(avg(CASE WHEN ok THEN 1 ELSE 0 END), 4) FROM (SELECT m, sid, L, bool_or(abs(wv[t] - y) <= 1e-6 * y) ok FROM x, range(1, 602) r(t)
            WHERE {col} IS NOT NULL AND t <= len(wv) AND (wl[t] IS NULL OR wl[t] <= {col}) AND (wl[t + 1] IS NULL OR wl[t + 1] > {col}) GROUP BY ALL) GROUP BY 1 ORDER BY 1""").fetchall()
        print(side, "read at", col, r, flush=True)
    print(side, "share of rows whose last snapshot repeats the previous timeNs:", con.sql("SELECT m, round(avg(CASE WHEN sdup THEN 1 ELSE 0 END), 4) FROM x GROUP BY 1 ORDER BY 1").fetchall())
