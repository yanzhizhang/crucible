"""Backs: docs/specs/SAMPLERS.md ZZAL (SZ residual). Runs on 22 (XTP lake + SCS dailies under /work).
ZZAL an/bn: where (receive time relative to the snapshot read) does our running sum p x q equal SCS's value? SZ focus."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]
con = duckdb.connect()
for side, f, w in (("ask", "an", "wa"), ("bid", "bn", "wb")):
    con.sql(f"""CREATE OR REPLACE TEMP TABLE x AS SELECT b.sid, b.L, b.sl, b.w0, b.wl, b.{w} wv, b.{'apq' if side == 'ask' else 'bpq'} e, s.{f} y, CASE WHEN b.sid >= 600000 THEN 'SH' ELSE 'SZ' END m,
        strftime(make_timestamp(b.L * 1000) + INTERVAL 8 HOUR, '%H') h FROM '{R}/ZZAL/{D}/sampler.parquet' s JOIN '/work/gt79x/E/c/l3bk/{D}_r0.parquet' b ON CAST(s.sid AS BIGINT) = b.sid AND CAST(round(s.rec_epoch*1000) AS BIGINT) = b.L""")
    con.sql("""CREATE OR REPLACE TEMP TABLE hh AS SELECT m, sid, L, list(o ORDER BY abs(o)) os, list(tp - sl ORDER BY abs(o)) tps FROM (SELECT m, sid, L, sl, w0 + t - 1 o, wl[t] tp FROM x, range(1, 602) r(t) WHERE t <= len(wv) AND abs(wv[t] - y) <= 1e-6 * y) GROUP BY ALL""")
    print(side, "ok at snapshot read / any in +-300:", con.sql("SELECT x.m, count(*), round(avg(CASE WHEN abs(y - e) <= 1e-6 * y THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN hh.os IS NOT NULL THEN 1 ELSE 0 END), 4) FROM x LEFT JOIN hh USING (sid, L) GROUP BY 1 ORDER BY 1").fetchall())
    print("  misses: nearest match offset (events), recv of that event - snapshot recv (ms):", con.sql("SELECT x.m, quantile_cont(os[1], [.05, .25, .5, .75, .95]), quantile_cont(tps[1] / 1000, [.05, .25, .5, .75, .95]) FROM x JOIN hh USING (sid, L) WHERE abs(y - e) > 1e-6 * y GROUP BY 1 ORDER BY 1").fetchall())
    print("  SZ ok by hour:", con.sql("SELECT h, round(avg(CASE WHEN abs(y - e) <= 1e-6 * y THEN 1 ELSE 0 END), 3) FROM x WHERE m = 'SZ' GROUP BY 1 ORDER BY 1").fetchall())
    print("  SZ worst sids:", con.sql("SELECT sid, round(avg(CASE WHEN abs(y - e) <= 1e-6 * y THEN 1 ELSE 0 END), 3) ok FROM x WHERE m = 'SZ' GROUP BY 1 ORDER BY 2 LIMIT 8").fetchall(),
          con.sql("SELECT quantile_cont(ok, [.1, .25, .5, .75]) FROM (SELECT sid, avg(CASE WHEN abs(y - e) <= 1e-6 * y THEN 1 ELSE 0 END) ok FROM x WHERE m = 'SZ' GROUP BY 1)").fetchall())
    print("  SZ snapshot recv - L (ms) for ok vs miss:", con.sql("SELECT abs(y - e) <= 1e-6 * y ok, quantile_cont(sl / 1000, [.1, .5, .9]) FROM x WHERE m = 'SZ' GROUP BY 1").fetchall())
