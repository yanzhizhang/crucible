"""Backs: docs/specs/RECV_CUT.md (ruled out: snapshot vs tick shift). Runs on 22 (XTP lake + SCS dailies under /work).
Two-stream model: snapshots seen at recv + ds, ticks/orders/trades at recv + dt (us); score src hit at (L+22ms) in us. One day."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; X = "/work/tickaudit_lake_xtp/merged"; D = sys.argv[1]
con = duckdb.connect(); con.sql("SET threads=32"); con.sql("SET memory_limit='150GB'")
sids = f"(SELECT DISTINCT CAST(sid AS BIGINT) FROM '{R}/ZZMS/{D}/sampler.parquet')"
parts = [("XSHE/szse_snap", "timeNs", 1), ("XSHE/szse_order", "transactTimeNs", 0), ("XSHE/szse_trade", "transactTimeNs", 0), ("XSHG/sse_snap", "timeNs", 1), ("XSHG/sse_tick", "tickTimeNs", 0)]
q = " UNION ALL ".join(f"SELECT securityId sid, {t} // 1000000 ems, first_local_ns // 1000 lus, {s} isnap FROM '{X}/{p}/day={D}/data.parquet' WHERE securityId IN {sids}" for p, t, s in parts)
con.sql(f"CREATE TEMP TABLE e AS {q}")
con.sql(f"CREATE TEMP TABLE s AS SELECT CAST(sid AS BIGINT) sid, CAST(round(src_epoch*1000) AS BIGINT) sms, CAST(round(rec_epoch*1000) AS BIGINT) * 1000 + 22000 c FROM '{R}/ZZMS/{D}/sampler.parquet'")
for ds in (-20000, -10000, -5000, -3000, -2000, -1000, -500, 0, 500, 1000, 2000, 3000, 5000, 10000, 20000):
    r = con.sql(f"""SELECT CASE WHEN s.sid >= 600000 THEN 'SH' ELSE 'SZ' END m, round(avg(CASE WHEN e2.ems = s.sms THEN 1 ELSE 0 END), 4) FROM s
        ASOF LEFT JOIN (SELECT sid, ems, lus + CASE WHEN isnap = 1 THEN {ds} ELSE 0 END su FROM e) e2 ON s.sid = e2.sid AND s.c > e2.su GROUP BY 1 ORDER BY 1""").fetchall()
    print(f"snap shift {ds / 1000:+.1f} ms: {r}", flush=True)
