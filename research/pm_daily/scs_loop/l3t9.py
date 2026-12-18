"""Backs: docs/specs/SAMPLERS.md ZZXC / ZZTS 09:30 label (opening auction). Runs on 22 (XTP lake + SCS dailies under /work).
SCS ZZXC / ZZTS 09:30 label vs the opening call auction's trades (exchange 09:15-09:30) from trades_day's file."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]; T = sys.argv[2]
con = duckdb.connect()
con.sql(f"""CREATE TEMP TABLE a AS SELECT sid, sum(qty) q, sum(amt) n, sum(CASE WHEN side = 1 THEN amt ELSE 0 END) nb, sum(CASE WHEN side = -1 THEN amt ELSE 0 END) ns, count(*) c,
    sum(CASE WHEN lsod - 0.022 <= 34200 THEN qty ELSE 0 END) q_recv FROM '{T}/trades_{D}.parquet' WHERE s >= 33300 AND s < 34200 GROUP BY 1""")
for fam, f, e in (("ZZXC", "q", "q"), ("ZZXC", "q", "q_recv"), ("ZZXC", "n", "n"), ("ZZTS", "q", "nb"), ("ZZTS", "q", "ns"), ("ZZTS", "q", "n")):
    r = con.sql(f"""SELECT CASE WHEN s.sid >= 600000 THEN 'SH' ELSE 'SZ' END m, count(*), round(avg(CASE WHEN s.{f} = coalesce(a.{e}, 0) THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(s.{f} - coalesce(a.{e}, 0)) <= 1e-6 * greatest(s.{f}, 1) THEN 1 ELSE 0 END), 4),
        round(avg(CASE WHEN s.{f} = 0 THEN 1 ELSE 0 END), 4), round(median(s.{f} / nullif(a.{e}, 0)), 5)
        FROM (SELECT CAST(sid AS BIGINT) sid, {f} FROM '{R}/{fam}/{D}/sampler.parquet' WHERE strftime(make_timestamp(CAST(round(rec_epoch * 1e6) AS BIGINT)) + INTERVAL 8 HOUR, '%H:%M:%S') = '09:30:00') s LEFT JOIN a USING (sid) GROUP BY 1 ORDER BY 1""").fetchall()
    print(f"{fam}.{f} 09:30 vs auction {e} (n, exact, 1e-6, SCS==0 share, r50):", r)
