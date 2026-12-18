"""Backs: docs/specs/SAMPLERS.md ZZQO. Runs on 22 (XTP lake + SCS dailies under /work).
ZZQO q: our lake builder (hstats_order_daily.py on the XTP lake) vs SCS's daily rows, per (sid, label)."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]; O = sys.argv[2]
con = duckdb.connect()
con.sql(f"""CREATE TEMP TABLE j AS SELECT CAST(s.sid AS BIGINT) sid, strftime(make_timestamp(CAST(round(s.rec_epoch * 1e6) AS BIGINT)) + INTERVAL 8 HOUR, '%H:%M:%S') lab, s.q y, o.q e,
    CASE WHEN CAST(s.sid AS BIGINT) >= 600000 THEN 'SH' ELSE 'SZ' END m FROM '{R}/ZZQO/{D}/sampler.parquet' s LEFT JOIN '{O}/ZZQO/{D}.parquet' o ON CAST(s.sid AS BIGINT) = CAST(o.sid AS BIGINT) AND o.label = strftime(make_timestamp(CAST(round(s.rec_epoch * 1e6) AS BIGINT)) + INTERVAL 8 HOUR, '%H:%M:%S')""")
print("labels SCS:", con.sql("SELECT list(DISTINCT lab ORDER BY lab) FROM j").fetchone()[0][:6], "...")
print(con.sql("""SELECT m, count(*), count(e), round(avg(CASE WHEN y = e THEN 1 ELSE 0 END), 4) ex, round(avg(CASE WHEN abs(y - e) <= 1e-3 * greatest(y, 1) THEN 1 ELSE 0 END), 4) r3, round(median(y / nullif(e, 0)), 5) r50, round(corr(y, e), 5) c
    FROM j WHERE NOT isnan(y) GROUP BY 1 ORDER BY 1""").fetchall())
print("by label (ex):", con.sql("SELECT lab, round(avg(CASE WHEN y = e THEN 1 ELSE 0 END), 3) FROM j WHERE NOT isnan(y) GROUP BY 1 ORDER BY 1").fetchall())
print("sample misses:", con.sql("SELECT sid, lab, y, e FROM j WHERE NOT isnan(y) AND y <> e ORDER BY random() LIMIT 8").fetchall())
