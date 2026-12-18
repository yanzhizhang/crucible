"""Backs: docs/specs/RECV_CUT.md (d = 22 ms per channel, half / half fit). Runs on 22 (XTP lake + SCS dailies under /work).
CH lane: per (day, sid, d) hits of src_epoch == exch ms of the last XTP event received before L + d (ZZMS rows).
Writes /work/gt79x/E/c/l3c/hits_<D>.parquet (day, sid, channel, d, hit, n); then l3c.py --fit does the half/half fit."""
import os, sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; X = "/work/tickaudit_lake_xtp/merged"; O = "/work/gt79x/E/c/l3c"; os.makedirs(O, exist_ok=True)
con = duckdb.connect(); con.sql("SET threads=32"); con.sql("SET memory_limit='150GB'")
if sys.argv[1:] != ["--fit"]:
    days = [d for d in sorted(os.listdir(f"{R}/ZZMS")) if os.path.exists(f"{X}/XSHE/szse_snap/day={d}/data.parquet")]
    print("days", days, flush=True)
    for D in days:
        if os.path.exists(f"{O}/hits_{D}.parquet"): continue
        sids = f"(SELECT DISTINCT CAST(sid AS BIGINT) FROM '{R}/ZZMS/{D}/sampler.parquet')"
        parts = [("XSHE/szse_snap", "timeNs"), ("XSHE/szse_order", "transactTimeNs"), ("XSHE/szse_trade", "transactTimeNs"), ("XSHG/sse_snap", "timeNs"), ("XSHG/sse_tick", "tickTimeNs")]
        q = " UNION ALL ".join(f"SELECT securityId sid, {t} // 1000000 ems, first_local_ns // 1000000 lms, {'NULL' if 'snap' in p else 'CAST(channel AS BIGINT)'} ch, {'1' if 'snap' in p else '0'} isnap FROM '{X}/{p}/day={D}/data.parquet' WHERE securityId IN {sids}" for p, t in parts)
        con.sql(f"CREATE OR REPLACE TEMP TABLE e AS {q}")
        con.sql("CREATE OR REPLACE TEMP TABLE chs AS SELECT sid, mode(ch) ch FROM e WHERE isnap = 0 GROUP BY 1")
        con.sql(f"CREATE OR REPLACE TEMP TABLE s AS SELECT CAST(sid AS BIGINT) sid, CAST(round(src_epoch*1000) AS BIGINT) sms, CAST(round(rec_epoch*1000) AS BIGINT) L FROM '{R}/ZZMS/{D}/sampler.parquet'")
        con.sql("CREATE OR REPLACE TEMP TABLE sg AS SELECT s.*, g.range d, s.L + g.range c FROM s, range(0, 61, 2) g")
        con.sql(f"""COPY (SELECT {D} AS dt, m.sid, chs.ch, d, sum(ok) hit, count(*) n FROM (SELECT sg.sid, sg.d, CASE WHEN e.ems = sg.sms THEN 1 ELSE 0 END ok
            FROM sg ASOF LEFT JOIN e ON sg.sid = e.sid AND sg.c > e.lms) m LEFT JOIN chs USING (sid) GROUP BY ALL) TO '{O}/hits_{D}.parquet'""")
        print(D, "done", flush=True)
else:
    con.sql(f"CREATE TEMP TABLE h AS SELECT *, CASE WHEN dense_rank() OVER (ORDER BY dt) % 2 = 1 THEN 'A' ELSE 'B' END half, CASE WHEN sid >= 600000 THEN 'SH' ELSE 'SZ' END mkt FROM '{O}/hits_*.parquet'")
    print("days", con.sql("SELECT count(DISTINCT dt) FROM h").fetchone()[0])
    con.sql("CREATE OR REPLACE TEMP TABLE h2 AS SELECT * EXCLUDE (ch), coalesce(ch, -1) ch, 1 g FROM h"); con.sql("DROP TABLE h"); con.sql("ALTER TABLE h2 RENAME TO h")
    for name, keys in (("global", "g"), ("market", "mkt"), ("channel", "mkt, ch"), ("sid", "mkt, ch, sid")):
        for fit, test in (("A", "B"), ("B", "A")):
            con.sql(f"CREATE OR REPLACE TEMP TABLE bd AS SELECT {keys}, arg_max(d, hs) bd FROM (SELECT {keys}, d, sum(hit) hs FROM h WHERE half = '{fit}' GROUP BY ALL) GROUP BY ALL")
            r = con.sql(f"SELECT mkt, round(sum(hit) / sum(n), 4) FROM h JOIN bd USING ({keys}) WHERE half = '{test}' AND d = bd GROUP BY 1 ORDER BY 1").fetchall()
            print(f"fit per {name} on {fit}, score on {test}: {r}", flush=True)
    print("per-channel best d (all days):", con.sql("SELECT mkt, ch, arg_max(d, s), round(max(s) / any_value(nn), 4), any_value(ns) FROM (SELECT mkt, ch, d, sum(hit) s, sum(n) nn, count(DISTINCT sid) ns FROM h GROUP BY ALL) GROUP BY 1, 2 ORDER BY 1, 2").fetchall())
    print("miss repeat: corr of per-sid miss rate at d=22 between halves:", con.sql("""WITH m AS (SELECT sid, half, 1 - sum(hit) / sum(n) mr FROM h WHERE d = 22 GROUP BY ALL)
        SELECT round(corr(a.mr, b.mr), 3), count(*) FROM m a JOIN m b ON a.sid = b.sid AND a.half = 'A' AND b.half = 'B'""").fetchone())
    print("worst sids at d=22:", con.sql("SELECT sid, ch, round(1 - sum(hit) / sum(n), 3) mr, count(DISTINCT dt) FROM h WHERE d = 22 GROUP BY 1, 2 ORDER BY mr DESC LIMIT 12").fetchall())
