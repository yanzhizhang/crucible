"""Backs: docs/specs/SAMPLERS.md ZZXC, ZZTS. Our trade-family dailies (hstats_trade_daily.py on the XTP lake) vs SCS's
daily rows per (sid, label). usage: l3tx.py <D> <out dir of hstats_trade_daily>."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]; O = sys.argv[2]
con = duckdb.connect()
for fam, fields in (("ZZXC", ("q", "n")), ("ZZTS", ("q",))):
    for f in fields:
        con.sql(f"""CREATE OR REPLACE TEMP TABLE j AS SELECT CAST(s.sid AS BIGINT) sid, strftime(make_timestamp(CAST(round(s.rec_epoch * 1e6) AS BIGINT)) + INTERVAL 8 HOUR, '%H:%M:%S') lab,
            s.{f} y, o.{f} e, CASE WHEN CAST(s.sid AS BIGINT) >= 600000 THEN 'SH' ELSE 'SZ' END m FROM '{R}/{fam}/{D}/sampler.parquet' s
            LEFT JOIN '{O}/{fam}/{D}.parquet' o ON CAST(s.sid AS BIGINT) = CAST(o.sid AS BIGINT) AND CAST(o.label AS VARCHAR) = strftime(make_timestamp(CAST(round(s.rec_epoch * 1e6) AS BIGINT)) + INTERVAL 8 HOUR, '%H:%M:%S')""")
        r = con.sql("""SELECT m, count(*), count(e), round(avg(CASE WHEN y = e THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - e) <= 1e-6 * greatest(abs(y), 1) THEN 1 ELSE 0 END), 4),
            round(avg(CASE WHEN abs(y - e) <= 1e-3 * greatest(abs(y), 1) THEN 1 ELSE 0 END), 4), round(median(y / nullif(e, 0)), 5) FROM j WHERE NOT isnan(y) GROUP BY 1 ORDER BY 1""").fetchall()
        print(fam, f, "(n, ours, exact, 1e-6, 1e-3, r50):", r)
        print("   worst labels:", con.sql("SELECT lab, round(avg(CASE WHEN abs(y - e) <= 1e-6 * greatest(abs(y), 1) THEN 1 ELSE 0 END), 3) ok FROM j WHERE NOT isnan(y) GROUP BY 1 ORDER BY 2 LIMIT 5").fetchall())
